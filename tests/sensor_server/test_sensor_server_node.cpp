#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "android_srf/nodes/sensor_server/sensor_server_node.hpp"
#include "android_srf/simulator/fake_phone.hpp"
#include "android_srf/simulator/sensor_server_messages.hpp"
#include "srf_engine/context.hpp"
#include "srf_engine/msgs.hpp"
#include "srf_engine/parameter_rpc.hpp"
#include "test_framework.hpp"

using namespace android_srf::simulator;
using android_srf::simulator::sensor_server::reading;

namespace msgs = srf_engine::msgs;
using Connection = FakePhone::Connection;

namespace {

constexpr std::int64_t kStart = 5'000'000'000;  // 5 s on the phone's clock

// Sends all three sensors at this rate, until the test is over or the connection is. Turning speed = number of the reading
void stream(const Connection& connection, double rate, int count = 1 << 30, bool orientation = true) {
  const auto begin = std::chrono::steady_clock::now();
  for (int i = 0; i <= count && !connection.done(); ++i) {
    const auto at = std::chrono::nanoseconds(static_cast<std::int64_t>(i * 1e9 / rate));
    std::this_thread::sleep_until(begin + at);
    if (!connection.send(text(reading("accelerometer", kStart + at.count(), "0,0,9.8")))) return;
    if (orientation && !connection.send(text(reading("rotation_vector", kStart + at.count(), "0,0,0.6,0.8,-1")))) return;
    if (i < count && !connection.send(text(reading("gyroscope", kStart + at.count(), "0,0," + std::to_string(i))))) return;
  }
}

// Everything a node says, while it runs
struct Watch {
  explicit Watch(srf_engine::Context& context) {
    imu_ = context.topics().subscribe<msgs::Imu>("imu/data", [this, &context](const msgs::Imu& m) {
      std::lock_guard<std::mutex> lock(mutex_);
      imus_.push_back(m);
      arrivals_.push_back(context.now());
    }, srf_engine::QOS_KEEP_ALL);
    health_ = context.topics().subscribe<msgs::DiagnosticArray>("diagnostics", [this](const msgs::DiagnosticArray& m) {
      std::lock_guard<std::mutex> lock(mutex_);
      for (const auto& status : m.status) {
        if (status.name == "Android" && status.message != srf_engine::DIAGNOSTIC_OFF) status_ = status;  // off = the node has ended: keep what it said before
      }
    });
  }
  std::vector<msgs::Imu> imus() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return imus_;
  }
  std::vector<double> arrivals() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return arrivals_;
  }
  msgs::DiagnosticStatus status() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return status_;
  }
  std::string value(const std::string& key) const {
    for (const auto& entry : status().values) {
      if (entry.key == key) return entry.value;
    }
    return "";
  }
  bool says(const std::string& what) const { return status().message.find(what) != std::string::npos; }

 private:
  mutable std::mutex mutex_;
  std::vector<msgs::Imu> imus_;     // (mutex_)
  std::vector<double> arrivals_;    // (mutex_)
  msgs::DiagnosticStatus status_;   // (mutex_)
  srf_engine::Subscription<msgs::Imu> imu_;
  srf_engine::Subscription<msgs::DiagnosticArray> health_;
};

bool wait_for(const std::function<bool()>& ready) {
  for (int i = 0; i < 1200 && !ready(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(5));
  return ready();
}

std::map<std::string, srf_engine::ParamValue> parameters(const FakePhone& phone, double period = 0.1) {
  return {{"port", static_cast<std::int64_t>(phone.port)}, {"diagnostics_period", period}};
}

}  // namespace

SRF_TEST(sensor_server_node_publishes_the_imu) {
  const FakePhone phone([](const Connection& connection, int) { stream(connection, 200.0); });
  srf_engine::Context context;
  const Watch watch(context);
  {
    const android_srf::SensorServerNode node(context, "sensor_server", parameters(phone, 0.3));
    CHECK(wait_for([&] { return watch.says("ok") && watch.value("angular_speed") != ""; }));
  }
  CHECK_EQ(0, static_cast<int>(watch.status().level));
  CHECK_EQ(std::string("9.800"), watch.value("acceleration"));
  CHECK_EQ(std::string("on"), watch.value("orientation"));
  CHECK_EQ(std::string("0"), watch.value("bad_messages"));
  CHECK(phone.requests().at(0).find("rotation_vector") != std::string::npos);
  const auto imus = watch.imus();
  CHECK(!imus.empty());
  if (imus.empty()) return;
  const auto& imu = imus.back();
  CHECK_EQ(std::string("imu_link"), imu.header.frame_id);
  CHECK_NEAR(9.8, imu.linear_acceleration.z, 1e-9);
  CHECK_NEAR(0.6, imu.orientation.z, 1e-9);
  CHECK(std::abs(imu.header.stamp - context.now()) < 4.0);  // this computer's clock, not the phone's (5 s)
}

SRF_TEST(sensor_server_node_loses_nothing_at_200_hz) {
  constexpr int kCount = 600;  // 3 s
  const FakePhone phone([](const Connection& connection, int number) {
    if (number == 0) stream(connection, 200.0, kCount);
    connection.hold();
  });
  srf_engine::Context context;
  const Watch watch(context);
  {
    const android_srf::SensorServerNode node(context, "sensor_server", parameters(phone));
    CHECK(wait_for([&] { return watch.imus().size() >= kCount; }));
  }
  const auto imus = watch.imus();
  CHECK_EQ(static_cast<std::size_t>(kCount), imus.size());
  for (std::size_t i = 0; i < imus.size(); ++i) CHECK_NEAR(static_cast<double>(i), imus[i].angular_velocity.z, 1e-9);
  for (std::size_t i = 1; i < imus.size(); ++i) CHECK(imus[i].header.stamp >= imus[i - 1].header.stamp);
  const auto arrivals = watch.arrivals();
  std::vector<double> gaps;
  for (std::size_t i = 1; i < arrivals.size(); ++i) gaps.push_back((arrivals[i] - arrivals[i - 1]) * 1e3);
  std::sort(gaps.begin(), gaps.end());
  if (!gaps.empty()) std::printf("    %zu of %d messages, arrival interval p50 %.2f p95 %.2f max %.2f ms\n", imus.size(), kCount, gaps[gaps.size() / 2], gaps[gaps.size() * 95 / 100], gaps.back());
}

SRF_TEST(sensor_server_node_switches_the_imu_off_and_on_while_it_runs) {
  using namespace srf_engine::msgs::rcl_interfaces;
  const FakePhone phone([](const Connection& connection, int) { stream(connection, 200.0); });
  srf_engine::Context context;
  const Watch watch(context);
  const android_srf::SensorServerNode node(context, "sensor_server", parameters(phone));
  const auto enable = [&](bool on) {
    SetParametersRequest request;
    request.parameters.push_back({"enable_imu", srf_engine::parameter_value_message(srf_engine::ParamValue{on})});
    const auto response = context.services().call<SetParametersRequest, SetParametersResponse>("sensor_server/set_parameters", request);
    CHECK(response.results.size() == 1 && response.results[0].successful);
  };
  CHECK(wait_for([&] { return watch.imus().size() > 20; }));
  enable(false);
  CHECK(wait_for([&] { return watch.says("connected, everything is off"); }));
  CHECK_EQ(0, static_cast<int>(watch.status().level));  // off is not a fault
  CHECK_EQ(std::string("true"), watch.value("connected"));
  CHECK_EQ(std::string("off"), watch.value("imu_rate"));
  const auto before = watch.imus().size();
  std::this_thread::sleep_for(std::chrono::milliseconds(300));
  CHECK_EQ(before, watch.imus().size());
  const double switched = context.now();
  enable(true);
  CHECK(wait_for([&] { return watch.imus().size() > before + 20; }));
  const auto imus = watch.imus();
  if (imus.size() > before) CHECK(imus[before].header.stamp > switched - 0.1);  // nothing from before the switch
  CHECK_EQ(std::size_t{1}, phone.requests().size());                            // the same connection
}

SRF_TEST(sensor_server_node_opens_the_gps_only_while_it_is_enabled) {
  using namespace srf_engine::msgs::rcl_interfaces;
  std::atomic<int> open{0};
  const FakePhone phone([&open](const Connection& connection, int) {
    if (connection.path != "/gps") return stream(connection, 200.0);
    ++open;
    for (int i = 0; !connection.done(); ++i) {
      if (!connection.send(text(android_srf::simulator::sensor_server::fix(kStart + i * 20'000'000LL, {45.5, 10.25, 120.0}, {3.0, 6.0})))) break;
      std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    --open;
  });
  srf_engine::Context context;
  const Watch watch(context);
  std::mutex mutex;
  std::vector<msgs::NavSatFix> fixes;
  const auto gps = context.topics().subscribe<msgs::NavSatFix>("gps/fix", [&](const msgs::NavSatFix& m) {
    std::lock_guard<std::mutex> lock(mutex);
    fixes.push_back(m);
  });
  const auto count = [&] {
    std::lock_guard<std::mutex> lock(mutex);
    return fixes.size();
  };
  const android_srf::SensorServerNode node(context, "sensor_server", parameters(phone));
  const auto enable = [&](bool on) {
    SetParametersRequest request;
    request.parameters.push_back({"enable_gps", srf_engine::parameter_value_message(srf_engine::ParamValue{on})});
    const auto response = context.services().call<SetParametersRequest, SetParametersResponse>("sensor_server/set_parameters", request);
    CHECK(response.results.size() == 1 && response.results[0].successful);
  };
  CHECK(wait_for([&] { return watch.imus().size() > 20 && watch.value("gps_rate") == "off"; }));
  CHECK_EQ(std::size_t{1}, phone.requests().size());  // where somebody is goes out only when asked for
  enable(true);
  CHECK(wait_for([&] { return count() > 5 && watch.says("ok") && watch.value("gps_rate") != "off"; }));
  {
    std::lock_guard<std::mutex> lock(mutex);
    CHECK_NEAR(45.5, fixes.back().latitude, 1e-9);
    CHECK_EQ(std::string("gps"), fixes.back().header.frame_id);
    CHECK(std::abs(fixes.back().header.stamp - context.now()) < 4.0);  // this computer's clock
  }
  enable(false);
  CHECK(wait_for([&] { return open == 0 && watch.value("gps_rate") == "off"; }));  // the phone's GPS may rest
  const auto before = count();
  std::this_thread::sleep_for(std::chrono::milliseconds(100));
  CHECK_EQ(before, count());
}

SRF_TEST(sensor_server_node_says_why_there_is_no_gps) {
  const FakePhone phone([](const Connection& connection, int) {
    if (connection.path != "/gps") return stream(connection, 200.0);
    (void)connection.send(close_frame(4009, "Location permission required"));
  });
  srf_engine::Context context;
  const Watch watch(context);
  auto all = parameters(phone);
  all["enable_gps"] = true;
  const android_srf::SensorServerNode node(context, "sensor_server", all);
  CHECK(wait_for([&] { return watch.says("connected, but no gps - the app closed the connection (4009: Location permission required)"); }));
  CHECK(!watch.imus().empty());
}

SRF_TEST(sensor_server_node_connects_again) {
  const FakePhone phone([](const Connection& connection, int number) {
    if (number == 0) {
      stream(connection, 200.0, 20);
      (void)connection.send(close_frame(4004, "Server stopped"));
    } else {
      stream(connection, 200.0);
    }
  });
  srf_engine::Context context;
  const Watch watch(context);
  const android_srf::SensorServerNode node(context, "sensor_server", parameters(phone));
  CHECK(wait_for([&] { return watch.says("the app closed the connection (4004: Server stopped)"); }));
  CHECK_EQ(2, static_cast<int>(watch.status().level));
  CHECK_EQ(std::string("false"), watch.value("connected"));
  CHECK(wait_for([&] { return watch.imus().size() > 100; }));
  CHECK_EQ(std::size_t{2}, phone.requests().size());
}

SRF_TEST(sensor_server_node_does_without_the_rotation_vector_when_the_phone_has_none) {
  const FakePhone phone([](const Connection& connection, int number) {
    if (number == 0) {
      (void)connection.send(close_frame(4001, "Sensor of type android.sensor.rotation_vector not found"));
    } else {
      stream(connection, 200.0, 1 << 30, false);
    }
  });
  srf_engine::Context context;
  const Watch watch(context);
  const android_srf::SensorServerNode node(context, "sensor_server", parameters(phone, 0.3));
  CHECK(wait_for([&] { return watch.says("ok"); }));
  CHECK_EQ(std::string("none"), watch.value("orientation"));
  const auto requests = phone.requests();
  CHECK(requests.size() == 2 && requests[0].find("rotation_vector") != std::string::npos && requests[1].find("rotation_vector") == std::string::npos);
  const auto imus = watch.imus();
  CHECK(!imus.empty() && imus.back().orientation_covariance[0] == -1.0);
}

SRF_TEST(sensor_server_node_says_what_is_wrong) {
  const auto says = [](const FakePhone& phone, double period, const std::string& what) {
    srf_engine::Context context;
    const Watch watch(context);
    const android_srf::SensorServerNode node(context, "sensor_server", parameters(phone, period));
    return wait_for([&] { return watch.says(what) && watch.status().level == 1; });
  };
  const FakePhone slow([](const Connection& connection, int) { stream(connection, 10.0); });
  CHECK(says(slow, 0.5, "Sampling Rate to 5000"));
  const FakePhone broken([](const Connection& connection, int) {
    while (!connection.done() && connection.send(text("{\"values\":[1,2]}"))) std::this_thread::sleep_for(std::chrono::milliseconds(10));
  });
  CHECK(says(broken, 0.1, "unexpected form"));
  const FakePhone partly([](const Connection& connection, int) {
    for (int i = 0; !connection.done() && connection.send(text(reading("gyroscope", kStart + i * 5'000'000, "0,0,0"))); ++i) {
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
  });
  CHECK(says(partly, 0.1, "no accelerometer, rotation vector data"));
}

SRF_TEST(sensor_server_node_ends_quickly) {
  const FakePhone phone([](const Connection& connection, int) { stream(connection, 200.0); });
  srf_engine::Context context;
  const Watch watch(context);
  auto begin = std::chrono::steady_clock::now();
  {
    const android_srf::SensorServerNode node(context, "sensor_server", parameters(phone));
    CHECK(wait_for([&] { return !watch.imus().empty(); }));
    begin = std::chrono::steady_clock::now();
  }
  CHECK(std::chrono::steady_clock::now() - begin < std::chrono::milliseconds(500));
}

SRF_TEST(sensor_server_node_reports_no_fault_while_it_shuts_down) {
  for (int i = 0; i < 10; ++i) {  // the moment is short
    const FakePhone phone([](const Connection& connection, int) { stream(connection, 200.0); });
    srf_engine::Context context;
    std::atomic<bool> running{false};
    std::atomic<int> faults{0};
    const auto health = context.topics().subscribe<msgs::DiagnosticArray>("diagnostics", [&](const msgs::DiagnosticArray& m) {
      for (const auto& status : m.status) {
        if (status.name != "Android") continue;
        if (running && status.level == 2) ++faults;
        if (status.message == "ok") running = true;
      }
    });
    {
      const android_srf::SensorServerNode node(context, "sensor_server", {{"port", static_cast<std::int64_t>(phone.port)}, {"diagnostics_period", 0.0002}, {"data_timeout", 60.0}});
      CHECK(wait_for([&] { return running.load(); }));
    }
    CHECK_EQ(0, faults.load());
  }
}
