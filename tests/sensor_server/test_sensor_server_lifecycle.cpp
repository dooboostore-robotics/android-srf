// The state of SensorServerNode follows the phone; a person's choice comes first
#include <atomic>
#include <chrono>
#include <string>
#include <thread>
#include <utility>

#include "android_srf/nodes/sensor_server/sensor_server_node.hpp"
#include "android_srf/simulator/fake_phone.hpp"
#include "android_srf/simulator/sensor_server_messages.hpp"
#include "srf_engine/context.hpp"
#include "test_framework.hpp"

using namespace std::chrono_literals;

namespace {
template <typename Ready>
bool eventually(const Ready& ready, std::chrono::milliseconds limit = 8000ms) {
  const auto end = std::chrono::steady_clock::now() + limit;
  while (!ready() && std::chrono::steady_clock::now() < end) std::this_thread::sleep_for(5ms);
  return ready();
}
template <typename Node>
bool state(const Node& node, const std::string& label) {
  return eventually([&] { return node.get_current_state().label == label; });
}

using android_srf::simulator::text;
struct Phone {  // everything 100 times a second, or only the GPS (no gyroscope)
  std::atomic<bool> plugged{true}, gyroscope{true};
  std::atomic<int> connections{0}, open{0};
  android_srf::simulator::FakePhone app{[this](const android_srf::simulator::FakePhone::Connection& connection, int) {
    if (!plugged) return;
    const bool gps = connection.path == "/gps";
    if (!gps && !gyroscope) {
      (void)connection.send(android_srf::simulator::close_frame(4001, "Sensor of type android.sensor.gyroscope not found"));
      return;
    }
    ++connections, ++open;
    for (std::int64_t stamp = 5'000'000'000; plugged && !connection.done(); stamp += 10'000'000) {
      connection.drain();
      bool sent = true;
      if (gps) {
        sent = connection.send(text(android_srf::simulator::sensor_server::fix(stamp, {45.5, 10.25, 120.0}, {3.0, 6.0})));
      } else {
        for (const auto& [sensor, values] : {std::pair{"accelerometer", "0,0,9.8"}, {"rotation_vector", "0,0,0.6,0.8,-1"}, {"gyroscope", "0,0,1"}})
          sent = sent && connection.send(text(android_srf::simulator::sensor_server::reading(sensor, stamp, values)));
      }
      if (!sent) break;
      std::this_thread::sleep_for(10ms);
    }
    --open;
  }};
};
struct Heard {
  explicit Heard(srf_engine::Context& context)
      : imu(context.topics().subscribe<srf_engine::msgs::Imu>("imu/data", [this](const srf_engine::msgs::Imu&) { ++imus; })),
        gps(context.topics().subscribe<srf_engine::msgs::NavSatFix>("gps/fix", [this](const srf_engine::msgs::NavSatFix&) { ++fixes; })) {}
  bool more() {
    const int before = imus;
    return eventually([&] { return imus > before + 2; });
  }
  std::atomic<int> imus{0}, fixes{0};
  srf_engine::Subscription<srf_engine::msgs::Imu> imu;
  srf_engine::Subscription<srf_engine::msgs::NavSatFix> gps;
};
}  // namespace

SRF_TEST(sensor_server_node_is_active_while_the_phone_is_there) {
  Phone phone;
  phone.plugged = false;
  srf_engine::Context context;
  Heard heard(context);
  {
    android_srf::SensorServerNode node(context, "sensor_server", {{"port", static_cast<std::int64_t>(phone.app.port)}});
    CHECK_EQ(std::string("inactive"), node.get_current_state().label);
    CHECK(!node.state_reason().empty());
    phone.plugged = true;
    CHECK(state(node, "active"));
    CHECK(heard.more());
    phone.plugged = false;
    CHECK(state(node, "inactive"));
    CHECK_EQ(1, static_cast<int>(node.diagnostic_status().level));
    phone.plugged = true;
    CHECK(state(node, "active"));
    CHECK(heard.more());

    CHECK(node.deactivate("not needed"));
    const int before = phone.connections;
    phone.plugged = false;
    CHECK(eventually([&] { return phone.open == 0; }));
    const int imus = heard.imus;
    phone.plugged = true;
    CHECK(eventually([&] { return phone.connections > before; }));  // it still looks for the phone
    std::this_thread::sleep_for(300ms);
    CHECK_EQ(std::string("inactive"), node.get_current_state().label);
    CHECK_EQ(std::string("not needed"), node.state_reason());
    CHECK_EQ(imus, heard.imus.load());
    CHECK(node.activate());
    CHECK(heard.more());

    CHECK(node.deactivate() && node.cleanup());
    CHECK(eventually([&] { return phone.open == 0; }));  // the connection is closed
    node.set_parameter("enable_gps", srf_engine::ParamValue{true});
    std::this_thread::sleep_for(200ms);
    CHECK_EQ(0, phone.open.load());  // and a switch does not open one
    CHECK(node.configure());
    (void)node.activate();  // active when the data comes
    CHECK(state(node, "active"));
    CHECK(heard.more());
    CHECK(eventually([&] { return heard.fixes > 0; }));
  }
  CHECK(eventually([&] { return phone.open == 0; }));
}

SRF_TEST(sensor_server_node_is_active_with_the_gps_alone) {
  Phone phone;
  phone.gyroscope = false;
  srf_engine::Context context;
  Heard heard(context);
  android_srf::SensorServerNode node(context, "sensor_server", {{"port", static_cast<std::int64_t>(phone.app.port)}, {"enable_gps", true}});
  CHECK(state(node, "active"));
  CHECK(eventually([&] { return heard.fixes > 3; }));
  node.set_parameter("enable_gps", srf_engine::ParamValue{false});
  CHECK(state(node, "inactive"));
}
