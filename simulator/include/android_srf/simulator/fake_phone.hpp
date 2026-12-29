#pragma once
// Stands in for an app on the phone: a WebSocket server on a free port of this computer (127.0.0.1). Used by the tests and by
// the simulated phone; needs no simulator.
#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "srf_engine/util/base64.hpp"
#include "srf_engine/util/hash.hpp"

namespace android_srf::simulator {

// One frame as a server sends it. first = FIN bit and opcode
inline std::string frame(int first, const std::string& payload) {
  std::string out(1, static_cast<char>(first));
  if (payload.size() < 126) {
    out += static_cast<char>(payload.size());
  } else if (payload.size() < 65536) {
    out += {126, static_cast<char>(payload.size() >> 8), static_cast<char>(payload.size())};
  } else {
    out += {127, 0, 0, 0, 0, static_cast<char>(payload.size() >> 24), static_cast<char>(payload.size() >> 16), static_cast<char>(payload.size() >> 8), static_cast<char>(payload.size())};
  }
  return out + payload;
}
inline std::string text(const std::string& payload) { return frame(0x81, payload); }
inline std::string close_frame(int code, const std::string& reason) {
  return frame(0x88, std::string{static_cast<char>(code >> 8), static_cast<char>(code)} + reason);
}

class FakePhone {
 public:
  // One connection. The app runs once the handshake is done
  class Connection {
   public:
    Connection(int fd, const std::atomic<bool>& done) : fd_(fd), done_(done) {}
    std::string path;  // what the client asked for
    [[nodiscard]] bool send(const std::string& bytes) const {
#ifdef MSG_NOSIGNAL
      constexpr int kFlags = MSG_NOSIGNAL;
#else
      constexpr int kFlags = 0;
#endif
      return ::send(fd_, bytes.data(), bytes.size(), kFlags) == static_cast<ssize_t>(bytes.size());
    }
    // The next frame of the client, unmasked: opcode and payload; "" = gone, or not masked, which a client must not do
    [[nodiscard]] std::string receive() const {
      std::string head = bytes(2);
      if (head.size() < 2 || (head[1] & 0x80) == 0) return {};
      const std::string mask = bytes(4);
      std::string payload = bytes(static_cast<std::size_t>(head[1] & 0x7F));
      for (std::size_t i = 0; i < payload.size(); ++i) payload[i] = static_cast<char>(payload[i] ^ mask[i % 4]);
      return std::string(1, static_cast<char>(head[0] & 0x0F)) + payload;
    }
    [[nodiscard]] std::string bytes(std::size_t size) const {
      std::string out;
      char byte = 0;
      while (out.size() < size) {
        pollfd one{fd_, POLLIN, 0};
        if (::poll(&one, 1, 20) == 0) {
          if (done_) break;
          continue;
        }
        if (::recv(fd_, &byte, 1, 0) != 1) break;
        out += byte;
      }
      return out;
    }
    // Throws away what the client sent (its answers to pings)
    void drain() const {
      char bytes[256];
      while (::recv(fd_, bytes, sizeof(bytes), MSG_DONTWAIT) > 0) {
      }
    }
    void hold() const {
      while (!done_) std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    [[nodiscard]] bool done() const { return done_; }

   private:
    int fd_;
    const std::atomic<bool>& done_;
  };
  using App = std::function<void(const Connection&, int)>;  // connection, its number from 0
  using Answer = std::function<std::string(const std::string&)>;  // the client's key → the whole HTTP answer

  explicit FakePhone(App app, Answer answer = right_answer) : app_(std::move(app)), answer_(std::move(answer)) {
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    socklen_t size = sizeof(address);
    server_ = ::socket(AF_INET, SOCK_STREAM, 0);
    if (server_ < 0 || ::bind(server_, reinterpret_cast<const sockaddr*>(&address), size) != 0 || ::listen(server_, 4) != 0 ||
        ::getsockname(server_, reinterpret_cast<sockaddr*>(&address), &size) != 0) {
      throw std::runtime_error("the fake phone finds no free port");
    }
    port = ntohs(address.sin_port);
    thread_ = std::thread([this] { serve(); });
  }
  ~FakePhone() {
    done_ = true;
    thread_.join();
    for (auto& thread : connections_) thread.join();
    ::close(server_);
  }
  FakePhone(const FakePhone&) = delete;
  FakePhone& operator=(const FakePhone&) = delete;

  int port = 0;
  // The first lines the client sent, one for each connection
  [[nodiscard]] std::vector<std::string> requests() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return requests_;
  }

  static std::string right_answer(const std::string& key) {
    const auto digest = srf_engine::hash::sha1(key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11");
    return "HTTP/1.1 101 Web Socket Protocol Handshake\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nsec-websocket-accept: " +
           srf_engine::base64::encode(digest.data(), digest.size()) + "\r\n\r\n";
  }

 private:
  void serve() {
    for (int number = 0; !done_;) {
      pollfd one{server_, POLLIN, 0};
      if (::poll(&one, 1, 20) <= 0) continue;
      const int fd = ::accept(server_, nullptr, nullptr);
      if (fd >= 0) connections_.emplace_back([this, fd, n = number++] { talk(fd, n); });
    }
  }
  void talk(int fd, int number) {  // a thread for each connection
#ifdef SO_NOSIGPIPE  // macOS
    const int on = 1;
    (void)::setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof(on));
#endif
    Connection connection(fd, done_);
    std::string head;
    while (head.find("\r\n\r\n") == std::string::npos) {
      const std::string byte = connection.bytes(1);
      if (byte.empty()) break;
      head += byte;
    }
    const std::string request = head.substr(0, head.find("\r\n"));
    {
      std::lock_guard<std::mutex> lock(mutex_);
      requests_.push_back(request);
    }
    if (const auto from = request.find(' '); from != std::string::npos) connection.path = request.substr(from + 1, request.rfind(' ') - from - 1);
    const auto key = head.find("Sec-WebSocket-Key: ");
    if (key != std::string::npos && connection.send(answer_(head.substr(key + 19, head.find("\r\n", key) - key - 19)))) app_(connection, number);
    ::close(fd);
  }

  const App app_;
  const Answer answer_;
  int server_ = -1;
  mutable std::mutex mutex_;
  std::vector<std::string> requests_;  // (mutex_)
  std::atomic<bool> done_{false};
  std::vector<std::thread> connections_;  // (thread_)
  std::thread thread_;
};

}  // namespace android_srf::simulator
