#include <cmath>
#include <string>

#include "android_srf/nodes/sensor_server/sensor_server_protocol.hpp"
#include "android_srf/simulator/sensor_server_messages.hpp"
#include "test_framework.hpp"

namespace server = android_srf::sensor_server;
using android_srf::simulator::sensor_server::reading;

SRF_TEST(sensor_server_path_names_the_sensors) {
  CHECK_EQ(std::string("/sensors/connect?types=%5B%22android.sensor.gyroscope%22%2C%22android.sensor.accelerometer%22%2C%22android.sensor.rotation_vector%22%5D"), server::path(true));
  CHECK_EQ(std::string("/sensors/connect?types=%5B%22android.sensor.gyroscope%22%2C%22android.sensor.accelerometer%22%5D"), server::path(false));
}

SRF_TEST(sensor_server_readings_are_decoded) {
  const auto gyroscope = server::parse(reading("gyroscope", 3925657519043709, "0.5,-0.25,1.5E-4"));
  CHECK(gyroscope.has_value());
  if (gyroscope) {
    CHECK(gyroscope->sensor == server::Sensor::Gyroscope);
    CHECK_NEAR(3925657.519043709, gyroscope->stamp, 1e-9);
    CHECK_NEAR(0.5, gyroscope->values[0], 1e-12);
    CHECK_NEAR(-0.25, gyroscope->values[1], 1e-12);
    CHECK_NEAR(1.5e-4, gyroscope->values[2], 1e-12);
  }
  const auto acceleration = server::parse(reading("accelerometer", 1, "0.31892395,-0.97802734,10.049896"));
  CHECK(acceleration && acceleration->sensor == server::Sensor::Accelerometer);
  CHECK(acceleration && std::abs(acceleration->values[2] - 10.049896) < 1e-12);
}

SRF_TEST(sensor_server_rotation_vector_may_have_3_4_or_5_values) {
  for (const std::string values : {"0,0,0.6", "0,0,0.6,0.8", "0,0,0.6,0.8,-1", "0,0,0.603,0.804,0.52"}) {
    const auto rotation = server::parse(reading("rotation_vector", 7, values));
    CHECK(rotation.has_value());
    if (!rotation) continue;
    CHECK_NEAR(0.6, rotation->values[2], 1e-9);
    CHECK_NEAR(0.8, rotation->values[3], 1e-9);
  }
  const auto half_turn = server::parse(reading("rotation_vector", 7, "0,0,1.0000001"));  // rounding: a little more than 1
  CHECK(half_turn && half_turn->values[3] == 0.0);
}

SRF_TEST(sensor_server_refuses_what_cannot_be) {
  const std::string whole = reading("gyroscope", 5, "1,2,3");
  for (std::size_t size = 0; size < whole.size(); ++size) CHECK(!server::parse(whole.substr(0, size)));
  CHECK(!server::parse(reading("light", 5, "1,2,3")));
  CHECK(!server::parse(reading("gyroscope", 5, "1,2")));
  CHECK(!server::parse(reading("gyroscope", 5, "")));
  CHECK(!server::parse(reading("gyroscope", 5, "1,\"NaN\",3")));  // how the app's JSON library writes it
  CHECK(!server::parse(reading("gyroscope", 5, "1,NaN,3")));
  CHECK(!server::parse(reading("gyroscope", 5, "1,1e300,3")));
  CHECK(!server::parse(reading("gyroscope", 5, "1,1e999,3")));
  CHECK(!server::parse(reading("gyroscope", 0, "1,2,3")));
  CHECK(!server::parse(reading("gyroscope", -5, "1,2,3")));
  CHECK(!server::parse(reading("rotation_vector", 5, "0,0,0.6,0.1")));  // not a rotation
  CHECK(!server::parse(reading("rotation_vector", 5, "0,0,1.5")));
  CHECK(!server::parse("[1,2,3]"));
  CHECK(!server::parse("{\"type\":\"android.sensor.gyroscope\",\"timestamp\":\"5\",\"values\":[1,2,3]}"));
  CHECK(!server::parse("{\"type\":\"android.sensor.gyroscope\",\"timestamp\":5,\"values\":3}"));
  CHECK(!server::parse(std::string(60000, '[')));
}

SRF_TEST(sensor_server_fixes_are_decoded) {
  using srf_engine::msgs::NavSatFix;
  const auto fix = server::parse_gps(android_srf::simulator::sensor_server::fix(5'500'000'000, {45.5, -10.25, 120.0}, {1.51 * 3.0, 6.0}));
  CHECK(fix.has_value());
  if (fix) {
    CHECK_NEAR(5.5, fix->header.stamp, 1e-9);
    CHECK_NEAR(45.5, fix->latitude, 1e-9);
    CHECK_NEAR(-10.25, fix->longitude, 1e-9);
    CHECK_NEAR(120.0, fix->altitude, 1e-9);
    CHECK_EQ(0, int{fix->status.status});
    CHECK_EQ(int{NavSatFix::COVARIANCE_TYPE_APPROXIMATED}, int{fix->position_covariance_type});
    CHECK_NEAR(9.0, fix->position_covariance[0], 1e-9);
    CHECK_NEAR(9.0, fix->position_covariance[4], 1e-9);
    CHECK_NEAR(36.0, fix->position_covariance[8], 1e-9);
  }
  const auto old = server::parse_gps("{\"latitude\":1,\"longitude\":2,\"accuracy\":1.51}");  // Android before 8
  CHECK(old && old->header.stamp == 0.0 && std::isnan(old->altitude) && std::abs(old->position_covariance[8] - 4.0) < 1e-9);
  const auto vague = server::parse_gps("{\"latitude\":1,\"longitude\":2,\"accuracy\":0}");
  CHECK(vague && vague->position_covariance_type == NavSatFix::COVARIANCE_TYPE_UNKNOWN);
  for (const std::string wrong : {"", "[]", "{\"latitude\":1}", "{\"latitude\":91,\"longitude\":2}", "{\"latitude\":1,\"longitude\":-180.5}", "{\"latitude\":\"1\",\"longitude\":2}"})
    CHECK(!server::parse_gps(wrong));
}
