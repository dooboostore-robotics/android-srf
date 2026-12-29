#include "android_srf/simulator/simulated_sensor_server.hpp"

#include <array>
#include <cmath>
#include <cstdio>
#include <random>
#include <utility>

#include "android_srf/simulator/sensor_server_messages.hpp"
#include "srf_engine/math.hpp"
#include "srf_simulator/runner.hpp"

namespace android_srf::simulator {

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
      options_(options),
      imu_(options.phone),
      gps_random_(options.phone.seed + 1),
      server_([this](const FakePhone::Connection& connection, int) { talk(connection, connection.path == "/gps" ? gps_ : sensors_); }) {
  std::mt19937 random(options.phone.seed);
  heading_ = srf_engine::math::from_yaw(options.phone.noisy ? std::normal_distribution<double>(0.0, options.compass_error)(random) : 0.0);
}

void SimulatedSensorServer::initialize(srf_simulator::SimHost& host, srf_simulator::RobotSlot& robot) {
  attach(robot.mount<srf_simulator::mounts::CameraMount>());
  if (mount_ == nullptr) std::fprintf(stderr, "[android_srf::simulator] the robot has no CameraMount - the phone sends nothing\n");
  host.runner().add_listener([this](srf_simulator::World& world) { step(world.time()); });
}

void SimulatedSensorServer::step(double time) {
  if (mount_ == nullptr) return;
  std::string out, fixes;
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
    if (r.phone_time >= gps_next_) {
      gps_next_ = std::floor(r.phone_time) + 1.0;
      fixes += fix(r.phone_time);
    }
    if (!truth_) continue;
    msgs::Imu truth;
    truth.header.stamp = r.time;
    truth.angular_velocity = r.truth.angular_velocity;
    truth.linear_acceleration = with_gravity(r.truth);
    truth.orientation = r.truth.orientation;
    truth_(truth);
  }
  send(sensors_, out);
  send(gps_, fixes);
}

void SimulatedSensorServer::send(Line& line, const std::string& bytes) {
  if (bytes.empty()) return;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!line.connected) return;  // nobody listens: the app drops it
    line.outbox += bytes;
  }
  news_.notify_all();
}

std::string SimulatedSensorServer::fix(double phone_time) {
  constexpr double kMetersPerDegree = 111'320.0;
  constexpr double kKeep = 0.98;  // of the error, each second
  std::normal_distribution<double> normal(0.0, options_.phone.noisy ? 1.0 : 0.0);
  const std::array<double, 3> sigma{options_.gps_error, options_.gps_error, 2.0 * options_.gps_error};
  for (std::size_t i = 0; i < sigma.size(); ++i) gps_error_[i] = kKeep * gps_error_[i] + std::sqrt(1.0 - kKeep * kKeep) * sigma[i] * normal(gps_random_);
  const auto body = mount_->base_pose();
  const auto& origin = options_.gps_origin;
  const std::array<double, 3> place{origin[0] + (body.y + gps_error_[1]) / kMetersPerDegree,
                                    origin[1] + (body.x + gps_error_[0]) / (kMetersPerDegree * std::cos(origin[0] * M_PI / 180.0)),
                                    origin[2] + mount_->base_height() + gps_error_[2]};
  return text(sensor_server::fix(static_cast<std::int64_t>(std::llround(phone_time * 1e9)), place, {1.51 * sigma[0], sigma[2]}));
}

void SimulatedSensorServer::talk(const FakePhone::Connection& connection, Line& line) {
  std::unique_lock<std::mutex> lock(mutex_);
  const int visit = ++line.visits;
  line.connected = true;
  line.outbox.clear();
  auto beat = std::chrono::steady_clock::now();
  while (!connection.done() && line.visits == visit) {
    news_.wait_for(lock, std::chrono::milliseconds(50), [&] { return !line.outbox.empty() || line.visits != visit; });
    if (line.visits != visit) break;
    std::string out = std::exchange(line.outbox, {});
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
  if (line.visits == visit) line.connected = false;
}

}  // namespace android_srf::simulator
