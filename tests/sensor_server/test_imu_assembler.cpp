#include <cmath>
#include <vector>

#include "android_srf/nodes/sensor_server/imu_assembler.hpp"
#include "test_framework.hpp"

using android_srf::sensor_server::ImuAssembler;
using android_srf::sensor_server::Reading;
using android_srf::sensor_server::Sensor;

namespace {
Reading gyroscope(double at, double z = 0.0) { return {Sensor::Gyroscope, at, {0.0, 0.0, z, 0.0}}; }
Reading acceleration(double at, double z) { return {Sensor::Accelerometer, at, {0.0, 0.0, z, 0.0}}; }
Reading rotation(double at, double yaw, double sign = 1.0) { return {Sensor::RotationVector, at, {0.0, 0.0, sign * std::sin(yaw / 2), sign * std::cos(yaw / 2)}}; }
}  // namespace

SRF_TEST(imu_assembler_brings_acceleration_and_orientation_to_the_time_of_the_gyroscope) {
  ImuAssembler assembler(true);
  CHECK(assembler.add(acceleration(10.000, 9.0), 0.0).empty());
  CHECK(assembler.add(rotation(10.002, 0.10), 0.0).empty());
  CHECK(assembler.add(gyroscope(10.004, 1.5), 1000.004).empty());  // waits for both
  CHECK(assembler.add(acceleration(10.005, 10.0), 0.0).empty());
  const auto complete = assembler.add(rotation(10.012, 0.20, -1.0), 0.0);  // the other sign: the same rotation
  CHECK_EQ(std::size_t{1}, complete.size());
  if (complete.empty()) return;
  CHECK_NEAR(1000.004, complete[0].header.stamp, 1e-9);
  CHECK_NEAR(1.5, complete[0].angular_velocity.z, 1e-12);
  CHECK_NEAR(9.8, complete[0].linear_acceleration.z, 1e-6);  // 4/5 of the way
  CHECK_NEAR(0.12, 2.0 * std::atan2(complete[0].orientation.z, complete[0].orientation.w), 1e-5);  // 2/10 of the way
  CHECK_NEAR(0.0, complete[0].orientation_covariance[0], 1e-12);
  CHECK_NEAR(0.0, complete[0].linear_acceleration_covariance[0], 1e-12);
}

SRF_TEST(imu_assembler_gives_one_message_for_each_gyroscope_reading) {
  ImuAssembler assembler(true);
  std::vector<double> stamps;
  const auto add = [&](const Reading& reading) {
    for (const auto& imu : assembler.add(reading, reading.stamp + 1000.0)) {
      stamps.push_back(imu.header.stamp);
      CHECK_NEAR(9.8, imu.linear_acceleration.z, 1e-9);
      CHECK_NEAR(0.0, imu.orientation_covariance[0], 1e-12);
    }
  };
  add(acceleration(9.999, 9.8));
  add(rotation(9.999, 0.0));
  for (int i = 0; i < 1000; ++i) {  // 500 Hz, acceleration at 250 Hz, orientation at 50 Hz and 5 ms behind
    const double at = 10.0 + 0.002 * i;
    add(gyroscope(at));
    if (i % 2 == 0) add(acceleration(at + 0.001, 9.8));
    if (i % 10 == 0) add(rotation(at - 0.005 + 0.02, 0.0));
  }
  add(acceleration(13.0, 9.8));
  add(rotation(13.0, 0.0));
  CHECK_EQ(std::size_t{1000}, stamps.size());
  for (std::size_t i = 0; i < stamps.size(); ++i) CHECK_NEAR(1010.0 + 0.002 * static_cast<double>(i), stamps[i], 1e-9);
}

SRF_TEST(imu_assembler_does_not_wait_forever) {
  ImuAssembler assembler(true);
  CHECK(assembler.add(acceleration(10.0, 9.8), 0.0).empty());
  CHECK(assembler.add(gyroscope(10.0), 1.0).empty());
  CHECK(assembler.add(acceleration(10.1, 9.8), 0.0).empty());
  const auto complete = assembler.add(acceleration(10.11, 9.8), 0.0);  // no rotation vector for more than 0.1 s
  CHECK_EQ(std::size_t{1}, complete.size());
  if (complete.empty()) return;
  CHECK_NEAR(9.8, complete[0].linear_acceleration.z, 1e-12);
  CHECK_NEAR(-1.0, complete[0].orientation_covariance[0], 1e-12);
  CHECK_NEAR(1.0, complete[0].orientation.w, 1e-12);

  ImuAssembler stale(false);  // the acceleration is from long ago: not used
  CHECK(stale.add(acceleration(9.0, 9.8), 0.0).empty());
  CHECK(stale.add(gyroscope(10.0), 1.0).empty());
  const auto late = stale.add(gyroscope(10.2), 1.2);
  CHECK_EQ(std::size_t{1}, late.size());
  if (!late.empty()) CHECK_NEAR(-1.0, late[0].linear_acceleration_covariance[0], 1e-12);
}

SRF_TEST(imu_assembler_works_without_a_rotation_vector) {
  ImuAssembler assembler(false);
  CHECK(assembler.add(gyroscope(10.0), 1.0).empty());
  const auto complete = assembler.add(acceleration(10.001, 9.8), 0.0);
  CHECK_EQ(std::size_t{1}, complete.size());
  if (!complete.empty()) CHECK_NEAR(-1.0, complete[0].orientation_covariance[0], 1e-12);
}

SRF_TEST(imu_assembler_drops_repeated_readings_and_starts_over_when_the_clock_does) {
  ImuAssembler assembler(false);
  CHECK(assembler.add(acceleration(500.0, 9.8), 0.0).empty());
  CHECK_EQ(std::size_t{1}, assembler.add(gyroscope(500.0), 1.0).size());
  CHECK(assembler.add(gyroscope(500.0), 1.1).empty());
  CHECK(assembler.add(gyroscope(499.9), 1.2).empty());
  CHECK(assembler.add(gyroscope(5.0), 2.0).empty());  // new clock, waits for the acceleration
  CHECK_EQ(std::size_t{1}, assembler.add(acceleration(5.0, 9.8), 0.0).size());
}
