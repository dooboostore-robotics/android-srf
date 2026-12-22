#pragma once

#include <array>
#include <deque>
#include <optional>
#include <vector>

#include "android_srf/nodes/sensor_server/sensor_server_protocol.hpp"
#include "srf_engine/msgs.hpp"

namespace android_srf::sensor_server {

// Joins the readings of the three sensors, which come one by one and each with its own time, into sensor_msgs/Imu.
// One message per gyroscope reading, at its time; acceleration and orientation are interpolated to that time. For this a
// gyroscope reading waits until both others have one of the same time or later, 0.1 s at most. What is then not known
// within 0.1 s is left out: its covariance[0] is -1 (ROS convention). Pure calculation.
class ImuAssembler {
 public:
  explicit ImuAssembler(bool orientation) : orientation_(orientation) {}

  // stamp: the time of the reading on this computer's clock, for the header (used for the gyroscope only).
  // Returns the messages that became complete, in order.
  [[nodiscard]] std::vector<srf_engine::msgs::Imu> add(const Reading& reading, double stamp);

 private:
  struct Waiting {
    Reading gyroscope;
    double stamp;  // this computer's clock
  };
  [[nodiscard]] srf_engine::msgs::Imu join(const Waiting& waiting) const;

  bool orientation_;
  std::array<double, kSensors> last_{};  // phone time of the last reading of each sensor
  std::deque<Waiting> waiting_;
  std::deque<Reading> accelerations_;
  std::deque<Reading> rotations_;
};

}  // namespace android_srf::sensor_server
