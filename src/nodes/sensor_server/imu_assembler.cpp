#include "android_srf/nodes/sensor_server/imu_assembler.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace android_srf::sensor_server {

namespace {

constexpr double kReach = 0.1;       // s: how long to wait for the others, and how old their value may be
constexpr std::size_t kKeep = 256;  // readings; at 1 kHz more than kReach

using Values = std::array<double, 4>;

// The value at a time: between the readings around it, or the nearest one when there is none on one side or a gap
std::optional<Values> value_at(const std::deque<Reading>& readings, double time) {
  if (readings.empty()) return std::nullopt;
  const auto after = std::lower_bound(readings.begin(), readings.end(), time, [](const Reading& r, double t) { return r.stamp < t; });
  const Reading& b = after == readings.end() ? readings.back() : *after;
  const Reading& a = after == readings.begin() ? b : *std::prev(after);
  const double gap = b.stamp - a.stamp;
  if (gap <= 0.0 || gap > kReach) {
    const Reading& nearest = std::abs(time - a.stamp) < std::abs(b.stamp - time) ? a : b;
    if (std::abs(nearest.stamp - time) > kReach) return std::nullopt;
    return nearest.values;
  }
  const double part = (time - a.stamp) / gap;
  double dot = 0.0;
  for (std::size_t i = 0; i < 4; ++i) dot += a.values[i] * b.values[i];
  const bool rotation = a.sensor == Sensor::RotationVector;
  const double sign = rotation && dot < 0.0 ? -1.0 : 1.0;  // q and -q are the same rotation
  Values out;
  double length = 0.0;
  for (std::size_t i = 0; i < 4; ++i) {
    out[i] = (1.0 - part) * a.values[i] + part * sign * b.values[i];
    length += out[i] * out[i];
  }
  if (rotation) {
    for (double& value : out) value /= std::sqrt(length);
  }
  return out;
}

}  // namespace

std::vector<srf_engine::msgs::Imu> ImuAssembler::add(const Reading& reading, double stamp) {
  double& last = last_[static_cast<std::size_t>(reading.sensor)];
  if (reading.stamp < last - 1.0) *this = ImuAssembler(orientation_);  // the phone's clock was set back: start over
  if (reading.stamp <= last) return {};                               // seen already
  last = reading.stamp;
  if (reading.sensor == Sensor::Gyroscope) {
    waiting_.push_back({reading, stamp});
  } else {
    auto& readings = reading.sensor == Sensor::Accelerometer ? accelerations_ : rotations_;
    readings.push_back(reading);
    if (readings.size() > kKeep) readings.pop_front();
  }
  const double others = orientation_ ? std::min(last_[1], last_[2]) : last_[1];
  const double newest = *std::max_element(last_.begin(), last_.end());
  std::vector<srf_engine::msgs::Imu> complete;
  while (!waiting_.empty()) {
    const double time = waiting_.front().gyroscope.stamp;
    if (others < time && newest - time <= kReach && waiting_.size() <= kKeep) break;
    complete.push_back(join(waiting_.front()));
    waiting_.pop_front();
  }
  return complete;
}

srf_engine::msgs::Imu ImuAssembler::join(const Waiting& waiting) const {
  srf_engine::msgs::Imu imu;
  imu.header.stamp = waiting.stamp;
  const auto& turning = waiting.gyroscope.values;
  imu.angular_velocity = {turning[0], turning[1], turning[2]};
  if (const auto a = value_at(accelerations_, waiting.gyroscope.stamp)) {
    imu.linear_acceleration = {(*a)[0], (*a)[1], (*a)[2]};
  } else {
    imu.linear_acceleration_covariance[0] = -1.0;
  }
  if (const auto q = value_at(rotations_, waiting.gyroscope.stamp)) {
    imu.orientation = {(*q)[0], (*q)[1], (*q)[2], (*q)[3]};
  } else {
    imu.orientation_covariance[0] = -1.0;
  }
  return imu;
}

}  // namespace android_srf::sensor_server
