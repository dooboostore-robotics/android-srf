#include "android_srf/web_socket_client.hpp"

#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <random>
#include <utility>

#include "srf_engine/util/base64.hpp"
#include "srf_engine/util/hash.hpp"
#include "srf_engine/util/strings.hpp"

namespace android_srf {

namespace {

constexpr int kSlice = 100;         // ms: how long a wait may keep stop() waiting
constexpr int kPingSlices = 10;     // = 1 s without a byte: ask whether the app is still there (a GPS may have nothing to say for minutes)
constexpr int kSilentSlices = 30;   // = 3 s without a byte: the connection is dead
constexpr std::size_t kMaxHead = 8U << 10;  // bytes of an HTTP answer
enum Opcode { kContinuation = 0, kText = 1, kBinary = 2, kClose = 8, kPing = 9, kPong = 10 };

std::string base64(const std::string& bytes) {
  return srf_engine::base64::encode(reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size());
}

// The value of a header in an HTTP answer ("" = not there)
std::string header(const std::string& head, const std::string& name) {
  const auto at = srf_engine::strings::lower(head).find("\r\n" + srf_engine::strings::lower(name) + ":");
  if (at == std::string::npos) return {};
  const auto from = at + name.size() + 3;
  return srf_engine::strings::trim(head.substr(from, head.find("\r\n", from) - from));
}

}  // namespace

WebSocketClient::WebSocketClient(Options options)
    : options_(std::move(options)), address_(options_.host + ":" + std::to_string(options_.port)) {}

WebSocketClient::~WebSocketClient() { stop(); }

void WebSocketClient::start(Path path, Session session) {
  if (worker_.joinable()) return;
  path_ = std::move(path);
  session_ = std::move(session);
  stop_ = false;
  worker_ = std::thread([this] { work(); });
}

void WebSocketClient::stop() {
  stop_ = true;
  if (worker_.joinable()) worker_.join();
}

std::string WebSocketClient::trouble() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return trouble_;
}

void WebSocketClient::work() {
  const auto say = [this](std::string trouble) {
    std::lock_guard<std::mutex> lock(mutex_);
    trouble_ = std::move(trouble);
  };
  while (!stop_) {
    close_code_ = 0;
    why_.clear();
    if (connect(path_())) {
      say("");
      connected_ = true;
      session_();
      if (stop_) (void)send_frame(kClose, "\x03\xE9");  // 1001 = going away
    }
    say(why_);
    connected_ = false;
    if (fd_ >= 0) ::close(fd_);
    fd_ = -1;
    for (int i = 0; i < 10 && !stop_; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(kSlice));
  }
}

bool WebSocketClient::fail(std::string why) {
  why_ = std::move(why);
  return false;
}

bool WebSocketClient::connect(const std::string& path) { return open() && handshake(path); }

bool WebSocketClient::open() {
  sockaddr_in to{};
  to.sin_family = AF_INET;
  to.sin_port = htons(static_cast<std::uint16_t>(options_.port));
  if (::inet_pton(AF_INET, options_.host.c_str(), &to.sin_addr) != 1) return fail("host must be an IPv4 address such as 127.0.0.1, not \"" + options_.host + "\"");
  fd_ = ::socket(AF_INET, SOCK_STREAM, 0);
  if (fd_ < 0 || ::fcntl(fd_, F_SETFL, O_NONBLOCK) != 0) return fail("no socket left on this computer");
#ifdef SO_NOSIGPIPE  // macOS
  const int on = 1;
  (void)::setsockopt(fd_, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof(on));
#endif
  int error = ::connect(fd_, reinterpret_cast<const sockaddr*>(&to), sizeof(to)) == 0 ? 0 : errno;
  for (int i = 0; error == EINPROGRESS && i < kSilentSlices && !stop_; ++i) {
    if (!wait(POLLOUT, kSlice)) continue;
    socklen_t size = sizeof(error);
    if (::getsockopt(fd_, SOL_SOCKET, SO_ERROR, &error, &size) != 0) error = errno;
  }
  if (error == 0) return true;
  if (error != ECONNREFUSED) return fail("no answer from " + address_ + " - is the phone on this network, and is that its address?");
  if (options_.host.rfind("127.", 0) == 0) {
    const std::string port = "tcp:" + std::to_string(options_.port);
    return fail("nothing listens on " + address_ + " - plug the phone in and run: adb forward " + port + " " + port);
  }
  return fail(address_ + " refuses the connection - open the app, start its server and compare the port");
}

bool WebSocketClient::handshake(const std::string& path) {
  const std::string key = base64(srf_engine::hash::random_hex(8));  // 16 bytes
  std::string head;
  // Through adb forward the connection always opens, and closes at once when no app listens on the phone
  const std::string no_answer = address_ + " took the connection and did not answer - open the app on the phone and start its server";
  if (!send("GET " + path + " HTTP/1.1\r\nHost: " + address_ + "\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: " + key +
            "\r\nSec-WebSocket-Version: 13\r\n\r\n")) {
    return fail(no_answer);
  }
  while (head.size() < 4 || head.compare(head.size() - 4, 4, "\r\n\r\n") != 0) {  // byte by byte: what follows is the first frame
    char byte = 0;
    if (head.size() >= kMaxHead) return fail("what listens on " + address_ + " is not the app's server");
    if (!read_exactly(&byte, 1)) return fail(no_answer);
    head += byte;
  }
  const auto accept = srf_engine::hash::sha1(key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11");  // RFC 6455, 1.3
  if (head.rfind("HTTP/1.1 101", 0) != 0 || header(head, "Sec-WebSocket-Accept") != srf_engine::base64::encode(accept.data(), accept.size())) {
    return fail("what listens on " + address_ + " is not the app's server");
  }
  return true;
}

bool WebSocketClient::read(std::string& message) {
  bool started = false, text = false;  // of the message, which may come in several frames
  message.clear();
  for (;;) {
    std::array<std::uint8_t, 10> head{};
    if (!read_exactly(head.data(), 2)) return fail("the app closed the connection or sent nothing for 3 s - is it still running?");
    const bool last = (head[0] & 0x80) != 0;
    const int opcode = head[0] & 0x0F;
    const bool control = opcode >= kClose;
    std::uint64_t size = head[1] & 0x7F;
    // Reserved bits, masked by the server, an unknown opcode, a control frame that is long or in pieces, a wrong continuation
    if ((head[0] & 0x70) != 0 || (head[1] & 0x80) != 0 || opcode > kPong || (opcode > kBinary && !control) ||
        (control ? !last || size > 125 : (opcode == kContinuation) != started)) {
      return fail("the app sent a broken WebSocket frame");
    }
    if (size >= 126) {
      const std::size_t bytes = size == 126 ? 2 : 8;
      if (!read_exactly(head.data(), bytes)) return fail("the connection was cut in the middle of a message");
      size = 0;
      for (std::size_t i = 0; i < bytes; ++i) size = size << 8 | head[i];
    }
    if (size > kMaxMessage - (control ? 0 : message.size())) return fail("the app sent a message of more than 64 KiB");
    std::string payload(static_cast<std::size_t>(size), '\0');
    if (!read_exactly(payload.data(), payload.size())) return fail("the connection was cut in the middle of a message");
    if (opcode == kClose) {
      on_close(payload);
      return false;
    }
    if (opcode == kPing && !send_frame(kPong, payload)) return fail("the connection was cut");
    if (control) continue;
    if (!started) text = opcode == kText;
    started = !last;
    message += payload;
    if (!last) continue;
    if (text) return true;
    message.clear();
  }
}

void WebSocketClient::on_close(const std::string& payload) {
  (void)send_frame(kClose, payload.substr(0, 2));
  why_ = "the app closed the connection";
  if (payload.size() < 2) return;
  close_code_ = static_cast<std::uint8_t>(payload[0]) << 8 | static_cast<std::uint8_t>(payload[1]);
  std::string reason = payload.substr(2);  // goes to logs and viewers
  std::replace_if(reason.begin(), reason.end(), [](char c) { return c < ' ' || c > '~'; }, '?');
  why_ += " (" + std::to_string(close_code_) + (reason.empty() ? "" : ": " + reason) + ")";
}

bool WebSocketClient::wait(short events, int milliseconds) const {
  pollfd one{fd_, events, 0};
  return ::poll(&one, 1, milliseconds) > 0;
}

bool WebSocketClient::read_exactly(void* to, std::size_t size) {
  auto* at = static_cast<char*>(to);
  int silent = 0;
  while (size > 0) {
    if (stop_) return false;
    const ssize_t got = ::recv(fd_, at, size, 0);
    if (got > 0) {
      at += got;
      size -= static_cast<std::size_t>(got);
      silent = 0;
    } else if (got == 0 || (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)) {
      return false;
    } else if (!wait(POLLIN, kSlice)) {
      if (++silent >= kSilentSlices) return false;
      if (silent % kPingSlices == 0 && connected_) (void)send_frame(kPing, "");  // connected_: after the handshake
    }
  }
  return true;
}

// Only short things are sent, one in a second at most: when they do not fit the socket's buffer, the connection is dead
bool WebSocketClient::send(const std::string& bytes) const {
#ifdef MSG_NOSIGNAL
  constexpr int kFlags = MSG_NOSIGNAL;
#else
  constexpr int kFlags = 0;
#endif
  return ::send(fd_, bytes.data(), bytes.size(), kFlags) == static_cast<ssize_t>(bytes.size());
}

// Control frames only (up to 125 bytes)
bool WebSocketClient::send_frame(int opcode, std::string payload) const {
  std::random_device random;
  std::string frame{static_cast<char>(0x80 | opcode), static_cast<char>(0x80 | payload.size())};
  std::array<char, 4> mask{};
  for (char& byte : mask) frame += byte = static_cast<char>(random() & 0xFF);
  for (std::size_t i = 0; i < payload.size(); ++i) frame += static_cast<char>(payload[i] ^ mask[i % 4]);
  return send(frame);
}

}  // namespace android_srf
