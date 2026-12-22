#include "android_srf/sim/simulated_sensor_server.hpp"

#include <array>
#include <cmath>
#include <cstdio>
#include <random>
#include <utility>

#include "android_srf/sim/sensor_server_messages.hpp"
#include "srf_engine/math.hpp"
#include "srf_simulator/runner.hpp"

namespace android_srf::sim {

namespace msgs = srf_engine::msgs;

namespace {
template <std::size_t N>
std::string list(const std::array<double, N>& values) {
  std::string out;
  for (const double value : values) {
    char text[32];
    std::snprintf(text, sizeof(text), "%s%.8g", out.empty() ? "" : ",", value);
    out += text;
  }
  return out;
}
}  // namespace

SimulatedSensorServer::SimulatedSensorServer(SimulatedSensorServerOptions options)
    : srf_simulator::SimPlugin({"android_srf.sensor_server", "Android phone (sim)", "1.0", {"CameraMount"}}),
      imu_(options.phone),
      server_([this](const FakePhone::Connection& connection, int) { talk(connection); }) {
  std::mt19937 random(options.phone.seed);
  heading_ = srf_engine::math::from_yaw(options.phone.noisy ? std::normal_distribution<double>(0.0, options.compass_error)(random) : 0.0);
}

void SimulatedSensorServer::initialize(srf_simulator::SimHost& host, srf_simulator::RobotSlot& robot) {
  attach(robot.mount<srf_simulator::mounts::CameraMount>());
  if (mount_ == nullptr) std::fprintf(stderr, "[android_srf::sim] the robot has no CameraMount - the phone sends nothing\n");
  host.runner().add_listener([this](srf_simulator::World& world) { step(world.time()); });
}

void SimulatedSensorServer::step(double time) {
  if (mount_ == nullptr) return;
  std::string out;
  for (const auto& r : imu_.step(time, *mount_)) {
    const auto stamp = static_cast<std::int64_t>(std::llround(r.phone_time * 1e9));
    const auto with_gravity = [](const auto& v) {  // TYPE_ACCELEROMETER
      return msgs::Vector3{v.acceleration.x + v.gravity.x, v.acceleration.y + v.gravity.y, v.acceleration.z + v.gravity.z};
    };
    const auto a = with_gravity(r.measured);
    const auto& w = r.measured.angular_velocity;
    const auto q = srf_engine::math::multiply(heading_, r.measured.orientation);
    out += text(sensor_server::reading("gyroscope", stamp, list<3>({w.x, w.y, w.z}))) + text(sensor_server::reading("accelerometer", stamp, list<3>({a.x, a.y, a.z}))) +
           text(sensor_server::reading("rotation_vector", stamp, list<5>({q.x, q.y, q.z, q.w, -1.0})));
    if (!truth_) continue;
    msgs::Imu truth;
    truth.header.stamp = r.time;
    truth.angular_velocity = r.truth.angular_velocity;
    truth.linear_acceleration = with_gravity(r.truth);
    truth.orientation = r.truth.orientation;
    truth_(truth);
  }
  if (out.empty()) return;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!connected_) return;  // nobody listens: the app drops it
    outbox_ += out;
  }
  news_.notify_one();
}

void SimulatedSensorServer::talk(const FakePhone::Connection& connection) {
  std::unique_lock<std::mutex> lock(mutex_);
  connected_ = true;
  outbox_.clear();
  auto beat = std::chrono::steady_clock::now();
  while (!connection.done()) {
    news_.wait_for(lock, std::chrono::milliseconds(50), [this] { return !outbox_.empty(); });
    std::string out = std::exchange(outbox_, {});
    lock.unlock();
    if (const auto now = std::chrono::steady_clock::now(); now - beat > std::chrono::seconds(1)) {  // also while the simulation is paused
      out += frame(0x89, "");  // ping
      beat = now;
      connection.drain();
    }
    const bool gone = !connection.send(out);
    lock.lock();
    if (gone) break;
  }
  connected_ = false;
}

}  // namespace android_srf::sim
