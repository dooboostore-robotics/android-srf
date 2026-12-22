#include "android_srf/nodes/sensor_server/sensor_server_node.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

#include "srf_engine/msgs.hpp"
#include "srf_engine/topic.hpp"
#include "srf_engine/util/strings.hpp"

namespace android_srf {

using sensor_server::Sensor;

namespace {
constexpr std::array<const char*, sensor_server::kSensors> kNames{"gyroscope", "accelerometer", "rotation vector"};  // Sensor
constexpr int kNoSuchSensor = 4001;  // the code the app closes a connection with
constexpr double kSlow = 50.0;       // Hz: below this someone forgot the app's Sampling Rate (5 Hz when it is installed)

const srf_engine::msgs::rcl_interfaces::ParameterDescriptor& read_only() {
  static const srf_engine::msgs::rcl_interfaces::ParameterDescriptor descriptor = [] {
    srf_engine::msgs::rcl_interfaces::ParameterDescriptor d;
    d.read_only = true;
    return d;
  }();
  return descriptor;
}
bool positive(double value) { return value > 0.0; }
double length(const srf_engine::msgs::Vector3& v) { return std::hypot(v.x, v.y, v.z); }
}  // namespace

SensorServerNode::SensorServerNode(srf_engine::Context& context, std::string name, std::map<std::string, srf_engine::ParamValue> parameters)
    : Node(context, std::move(name), std::move(parameters)),
      enable_imu_(declare_parameter<bool>("enable_imu", true, nullptr, [this](const bool&) {
        std::lock_guard<std::mutex> lock(mutex_);
        counts_.at.fill(this->now());  // just switched on: give it data_timeout before it is missed
      })),
      imu_topic_(declare_parameter<std::string>("imu_topic", "imu/data", read_only()).value()),
      imu_frame_(declare_parameter<std::string>("imu_frame", "imu_link", read_only()).value()),
      socket_({declare_parameter<std::string>("host", "127.0.0.1", read_only()).value(),
               static_cast<int>(declare_parameter<std::int64_t>("port", 8080, read_only(), [](const std::int64_t& port) { return port > 0 && port < 65536; }).value())}) {
  const double period = declare_parameter<double>("diagnostics_period", 1.0, positive, [this](const double& value) {
    diagnostics_timer_.cancel();
    diagnostics_timer_ = create_timer(value, [this] { publish_diagnostics(); });
  });
  data_timeout_ = declare_parameter<double>("data_timeout", 1.0, positive);
  diagnostics_name_ = declare_parameter<std::string>("diagnostics_name", "Android");
  reported_at_ = now();
  socket_.start([this] { return sensor_server::path(orientation_); }, [this] { read_messages(); });
  diagnostics_timer_ = create_timer(period, [this] { publish_diagnostics(); });
}

SensorServerNode::~SensorServerNode() {
  shutdown();  // first: the closed connection is no fault to report
  socket_.stop();
}

void SensorServerNode::read_messages() {
  sensor_server::ImuAssembler assembler(orientation_);
  std::string message;
  while (socket_.read(message)) {
    if (enable_imu_) {
      on_message(message, assembler);
    } else {
      assembler = sensor_server::ImuAssembler(orientation_);  // nothing old when it is switched on again
    }
  }
  // The app refuses all sensors when the phone lacks one: try without the rotation vector (and with it, the next time)
  if (socket_.close_code() == kNoSuchSensor) orientation_ = !orientation_;
}

void SensorServerNode::on_message(const std::string& message, sensor_server::ImuAssembler& assembler) {
  const auto reading = sensor_server::parse(message);
  if (!reading) {
    std::lock_guard<std::mutex> lock(mutex_);
    ++counts_.bad;
    return;
  }
  const double arrived = now();
  auto complete = assembler.add(*reading, reading->sensor == Sensor::Gyroscope ? clock_.to_local(reading->stamp, arrived) : 0.0);
  {
    std::lock_guard<std::mutex> lock(mutex_);
    counts_.at[static_cast<std::size_t>(reading->sensor)] = arrived;
    counts_.imu += complete.size();
    if (!complete.empty()) {
      counts_.angular_speed = length(complete.back().angular_velocity);
      counts_.acceleration = length(complete.back().linear_acceleration);
    }
  }
  for (auto& imu : complete) {
    imu.header.frame_id = imu_frame_;
    publish(imu_topic_, std::move(imu), srf_engine::QOS_SENSOR_DATA);
  }
}

void SensorServerNode::publish_diagnostics() {
  using srf_engine::strings::fixed;
  const double time = now();
  Counts counts;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    counts = counts_;
  }
  const double elapsed = time - reported_at_;
  const double rate = elapsed > 0.0 ? static_cast<double>(counts.imu - reported_.imu) / elapsed : 0.0;
  const bool connected = socket_.is_connected();
  const bool enabled = enable_imu_;
  const bool orientation = orientation_;
  std::string missing;
  for (std::size_t i = 0; i < (orientation ? counts.at.size() : counts.at.size() - 1); ++i) {
    if (counts.at[i] < 0.0 || time - counts.at[i] > data_timeout_.value()) missing += (missing.empty() ? "" : ", ") + std::string(kNames[i]);
  }

  srf_engine::msgs::DiagnosticStatus status;
  status.name = diagnostics_name_.value();
  status.hardware_id = "SensorServer";
  const auto add = [&status](std::string key, std::string value) { status.values.push_back({std::move(key), std::move(value)}); };
  add("connected", connected ? "true" : "false");
  add("imu_rate", enabled ? fixed(rate, 1) : "off");
  if (enabled) {
    add("orientation", orientation ? "on" : "none");  // none = the phone has no rotation vector
    if (const double newest = *std::max_element(counts.at.begin(), counts.at.end()); newest >= 0.0) add("sample_age", fixed(time - newest));
    if (missing.empty()) {
      add("angular_speed", fixed(counts.angular_speed * 180.0 / std::numbers::pi));  // deg/s
      add("acceleration", fixed(counts.acceleration));                               // m/s²
    }
  }
  add("bad_messages", std::to_string(counts.bad));

  status.level = 1;
  const bool flowing = connected && enabled && missing.empty();
  if (!connected) {
    status.level = 2;
    status.message = socket_.trouble();
    if (status.message.empty()) status.message = "connecting";
  } else if (!enabled) {
    status.level = 0;
    status.message = "connected, everything is off";
  } else if (counts.bad != reported_.bad) {
    status.message = "messages with an unexpected form are dropped (bad_messages)";
  } else if (!missing.empty()) {
    status.message = "connected, but no " + missing + " data - stop and start the server in the app";
  } else if (steady_ && flowing && rate < kSlow) {
    status.message = "only " + fixed(rate, 0) + " Hz - set Sampling Rate to 5000 in the app's settings, then stop and start its server";
  } else {
    status.level = 0;
    status.message = "ok";
  }
  steady_ = flowing;
  reported_ = counts;
  reported_at_ = time;
  if (status.message != said_) {
    said_ = status.message;
    if (status.level == 0) {
      logger().info("Android: %s", said_.c_str());
    } else {
      logger().warn("Android: %s", said_.c_str());
    }
  }
  srf_engine::msgs::DiagnosticArray array;
  array.header.stamp = time;
  array.status.push_back(std::move(status));
  publish("diagnostics", std::move(array));
}

}  // namespace android_srf
