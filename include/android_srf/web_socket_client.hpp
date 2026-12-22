#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <thread>

namespace android_srf {

// A client for an app on the phone that runs a WebSocket server (RFC 6455, unencrypted, text messages, no extensions).
// Knows nothing about the app: a thread connects, calls the session, which read()s until it gives up, and connects again.
class WebSocketClient {
 public:
  struct Options {
    std::string host;  // IPv4 address: 127.0.0.1 through `adb forward`, or the phone's on the network
    int port = 0;
  };
  using Path = std::function<std::string()>;   // what to ask for (path and query, already percent-encoded), at each connection
  using Session = std::function<void()>;       // called on the client's thread for each connection
  static constexpr std::size_t kMaxMessage = 64U << 10;  // bytes; a longer message ends the connection

  explicit WebSocketClient(Options options);
  ~WebSocketClient();
  WebSocketClient(const WebSocketClient&) = delete;
  WebSocketClient& operator=(const WebSocketClient&) = delete;

  [[nodiscard]] const Options& options() const { return options_; }
  void start(Path path, Session session);
  void stop();
  // For the session only: waits for one text message (binary ones are skipped, pings are answered).
  // false = closed, silent for 3 s (no answer to pings either), broken, or stop()
  [[nodiscard]] bool read(std::string& message);
  // For the session only: the code the app closed this connection with, 0 = it did not say
  [[nodiscard]] int close_code() const { return close_code_; }
  [[nodiscard]] bool is_connected() const { return connected_; }
  // Why there is no connection, in words that say what to do ("" before the first try and while connected)
  [[nodiscard]] std::string trouble() const;

 private:
  void work();
  [[nodiscard]] bool connect(const std::string& path);
  [[nodiscard]] bool open();
  [[nodiscard]] bool handshake(const std::string& path);
  [[nodiscard]] bool wait(short events, int milliseconds) const;
  [[nodiscard]] bool read_exactly(void* to, std::size_t size);
  [[nodiscard]] bool send(const std::string& bytes) const;
  [[nodiscard]] bool send_frame(int opcode, std::string payload) const;
  void on_close(const std::string& payload);
  [[nodiscard]] bool fail(std::string why);  // false

  const Options options_;
  const std::string address_;  // host:port
  Path path_;
  Session session_;
  int fd_ = -1;         // (the client's thread)
  int close_code_ = 0;  // (the client's thread)
  std::string why_;     // (the client's thread) why this connection is over
  std::atomic<bool> stop_{false};
  std::atomic<bool> connected_{false};
  mutable std::mutex mutex_;
  std::string trouble_;  // (mutex_)
  std::thread worker_;
};

}  // namespace android_srf
