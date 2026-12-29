#include <atomic>
#include <chrono>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "android_srf/simulator/fake_phone.hpp"
#include "android_srf/web_socket_client.hpp"
#include "test_framework.hpp"

using namespace android_srf::simulator;

namespace {

// Runs a client against the phone until it has the messages, or the trouble, and returns both
struct Result {
  std::vector<std::string> messages;
  std::string trouble;
  int close_code = 0;
};
Result talk(int port, std::size_t messages, const std::string& host = "127.0.0.1") {
  std::mutex mutex;
  Result result;
  android_srf::WebSocketClient client({host, port});
  client.start([] { return std::string("/some/path?x=%5B1%5D"); },
               [&] {
                 std::string message;
                 while (client.read(message)) {
                   std::lock_guard<std::mutex> lock(mutex);
                   result.messages.push_back(message);
                 }
                 std::lock_guard<std::mutex> lock(mutex);
                 result.close_code = client.close_code();
               });
  for (int i = 0; i < 1000; ++i) {
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
    std::lock_guard<std::mutex> lock(mutex);
    if (messages > 0 ? result.messages.size() >= messages : !client.trouble().empty()) break;
  }
  result.trouble = client.trouble();
  client.stop();
  return result;
}

// What the client says when the phone sends these bytes after the handshake
std::string trouble_with(const std::string& bytes) {
  FakePhone phone([&](const FakePhone::Connection& connection, int) {
    (void)connection.send(bytes);
    connection.hold();
  });
  return talk(phone.port, 0).trouble;
}

bool has(const std::string& where, const std::string& what) { return where.find(what) != std::string::npos; }

}  // namespace

SRF_TEST(web_socket_client_reads_messages_of_every_form) {
  const std::string big(android_srf::WebSocketClient::kMaxMessage, 'x');
  std::string pong, bye;
  {
    FakePhone phone([&](const FakePhone::Connection& connection, int) {
      const std::string all = text("short") + text(std::string(200, 'm')) + frame(0x01, "in ") + frame(0x89, "are you there") + frame(0x00, "three ") +
                              frame(0x80, "pieces") + frame(0x82, "binary") + text("") + text(big);
      for (std::size_t i = 0; i < 300; ++i) CHECK(connection.send(all.substr(i, 1)));  // may arrive in pieces
      CHECK(connection.send(all.substr(300)));
      pong = connection.receive();
      bye = connection.receive();
    });
    const Result result = talk(phone.port, 5);
    CHECK_EQ(std::size_t{5}, result.messages.size());
    if (result.messages.size() == 5) {
      CHECK_EQ(std::string("short"), result.messages[0]);
      CHECK_EQ(std::string(200, 'm'), result.messages[1]);
      CHECK_EQ(std::string("in three pieces"), result.messages[2]);
      CHECK_EQ(std::string(""), result.messages[3]);  // the binary message before it was skipped
      CHECK(result.messages[4] == big);
    }
    CHECK_EQ(std::string("GET /some/path?x=%5B1%5D HTTP/1.1"), phone.requests().at(0));
  }
  CHECK_EQ(std::string("\x0A""are you there"), pong);
  CHECK_EQ(std::string("\x08\x03\xE9"), bye);  // stop() says goodbye
}

SRF_TEST(web_socket_client_asks_a_silent_app_whether_it_is_still_there) {
  std::string first;
  std::atomic<bool> lost{false};
  FakePhone phone([&](const FakePhone::Connection& connection, int number) {
    if (number > 0) return connection.hold();
    for (int i = 0; i < 4; ++i) {  // 4 s without a message, but it answers
      const std::string ping = connection.receive();
      if (i == 0) first = ping;
      if (ping.empty() || !connection.send(frame(0x8A, ""))) {
        lost = true;
        return;
      }
    }
    (void)connection.send(text("at last"));
    connection.hold();
  });
  const Result result = talk(phone.port, 1);
  CHECK_EQ(std::vector<std::string>{"at last"}.size(), result.messages.size());
  CHECK(!lost);
  CHECK_EQ(std::string("\x09"), first);
}

SRF_TEST(web_socket_client_ends_the_connection_on_broken_frames) {
  CHECK(has(trouble_with(frame(0xC1, "reserved bit")), "broken WebSocket frame"));
  CHECK(has(trouble_with(frame(0x83, "unknown opcode")), "broken WebSocket frame"));
  CHECK(has(trouble_with(frame(0x8B, "unknown opcode")), "broken WebSocket frame"));
  CHECK(has(trouble_with(frame(0x80, "continues nothing")), "broken WebSocket frame"));
  CHECK(has(trouble_with(frame(0x01, "one") + text("another in the middle")), "broken WebSocket frame"));
  CHECK(has(trouble_with(frame(0x09, "ping in pieces")), "broken WebSocket frame"));
  CHECK(has(trouble_with(frame(0x89, std::string(126, 'p'))), "broken WebSocket frame"));
  CHECK(has(trouble_with("\x81\x85mask12345"), "broken WebSocket frame"));  // only clients mask
  const std::string half(android_srf::WebSocketClient::kMaxMessage / 2 + 1, 'x');
  CHECK(has(trouble_with(frame(0x01, half) + frame(0x80, half)), "more than 64 KiB"));
  CHECK(has(trouble_with("\x81\x7F" + std::string(8, '\xFF')), "more than 64 KiB"));  // 2^64 - 1 bytes
}

SRF_TEST(web_socket_client_says_why_the_app_closed) {
  std::string answer;
  {
    FakePhone phone([&](const FakePhone::Connection& connection, int) {
      CHECK(connection.send(close_frame(4004, "Server\nstopped")));
      if (answer.empty()) answer = connection.receive();
    });
    const Result result = talk(phone.port, 0);
    CHECK_EQ(std::string("the app closed the connection (4004: Server?stopped)"), result.trouble);
    CHECK_EQ(4004, result.close_code);
  }
  CHECK_EQ(std::string("\x08\x0F\xA4"), answer);
}

SRF_TEST(web_socket_client_says_what_to_do_without_a_connection) {
  const auto nothing = [](const FakePhone::Connection&, int) {};
  int free_port = 0;
  {
    const FakePhone phone(nothing);
    free_port = phone.port;
  }
  const std::string port = std::to_string(free_port);
  CHECK(has(talk(free_port, 0).trouble, "run: adb forward tcp:" + port + " tcp:" + port));
  CHECK(has(talk(free_port, 0, "phone.local").trouble, "host must be an IPv4 address"));
  {
    const FakePhone phone(nothing, [](const std::string&) { return std::string(); });  // adb forward with no app behind it
    CHECK(has(talk(phone.port, 0).trouble, "open the app on the phone and start its server"));
  }
  for (const std::string answer : {"HTTP/1.1 404 Not Found\r\n\r\n", "HTTP/1.1 101 Fine\r\nSec-WebSocket-Accept: bm90IGl0\r\n\r\n", "HTTP/1.1 101 Fine\r\n\r\n"}) {
    const FakePhone phone(nothing, [&](const std::string&) { return answer; });
    CHECK(has(talk(phone.port, 0).trouble, "is not the app's server"));
  }
  const FakePhone phone(nothing, [](const std::string&) { return std::string(9000, 'x'); });
  CHECK(has(talk(phone.port, 0).trouble, "is not the app's server"));
}

SRF_TEST(web_socket_client_stops_quickly) {
  const auto time_to_stop = [](const std::string& host, int port) {
    android_srf::WebSocketClient client({host, port});
    client.start([] { return std::string("/"); },
                 [&] {
                   std::string message;
                   while (client.read(message)) {
                   }
                 });
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    const auto begin = std::chrono::steady_clock::now();
    client.stop();
    return std::chrono::steady_clock::now() - begin;
  };
  const FakePhone silent([](const FakePhone::Connection& connection, int) { connection.hold(); });
  CHECK(time_to_stop("127.0.0.1", silent.port) < std::chrono::milliseconds(500));  // connected, waiting for a message
  const FakePhone mute([](const FakePhone::Connection&, int) {}, [](const std::string&) {
    std::this_thread::sleep_for(std::chrono::seconds(1));
    return std::string();
  });
  CHECK(time_to_stop("127.0.0.1", mute.port) < std::chrono::milliseconds(500));    // waiting for the handshake
  CHECK(time_to_stop("192.0.2.1", 1) < std::chrono::milliseconds(500));            // connecting to nowhere (TEST-NET)
}
