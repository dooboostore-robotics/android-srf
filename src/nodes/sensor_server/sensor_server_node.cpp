#include "android_srf/nodes/sensor_server/sensor_server_node.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

#include "srf_engine/msgs.hpp"
#include "srf_engine/util/strings.hpp"

namespace android_srf {

using sensor_server::Sensor;

namespace {
constexpr std::array<const char*, sensor_server::kSensors> kNames{"gyroscope", "accelerometer", "rotation vector"};  // Sensor
constexpr int kNoSuchSensor = 4001;  // the code the app closes a connection with
constexpr double kGpsPause = 10.0;   // s that a fix may take longer than other data: one comes in a second, and the first one takes a while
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
    : LifecycleNode(context, std::move(name), std::move(parameters)),
      enable_imu_(declare_parameter<bool>("enable_imu", true, nullptr, [this](const bool&) {
        std::lock_guard<std::mutex> lock(mutex_);
        counts_.at.fill(this->now());  // just switched on: give it data_timeout before it is missed
      })),
      imu_topic_(declare_parameter<std::string>("imu_topic", "imu/data", read_only()).value()),
      imu_frame_(declare_parameter<std::string>("imu_frame", "imu_link", read_only()).value()),
      gps_topic_(declare_parameter<std::string>("gps_topic", "gps/fix", read_only()).value()),
      gps_frame_(declare_parameter<std::string>("gps_frame", "gps", read_only()).value()),
      socket_({declare_parameter<std::string>("host", "127.0.0.1", read_only()).value(),
               static_cast<int>(declare_parameter<std::int64_t>("port", 8080, read_only(), [](const std::int64_t& port) { return port > 0 && port < 65536; }).value())}),
      gps_socket_(socket_.options()) {
  const double period = declare_parameter<double>("diagnostics_period", 1.0, positive, [this](const double& value) {
    diagnostics_timer_.cancel();
    diagnostics_timer_ = create_timer(value, [this] { publish_diagnostics(); });
  });
  data_timeout_ = declare_parameter<double>("data_timeout", 1.0, positive);
  diagnostics_name_ = declare_parameter<std::string>("diagnostics_name", "Android");
  reported_at_ = now();
  enable_gps_ = declare_parameter<bool>("enable_gps", false, nullptr, [this](const bool& on) {
    if (get_current_state().id != State::PRIMARY_STATE_UNCONFIGURED) switch_gps(on);  // else on_configure takes the new value
  });
  diagnostics_timer_ = create_timer(period, [this] { publish_diagnostics(); });
  create_wall_timer(0.1, [this] { follow_device(there(), there() ? "data comes" : trouble()); });
  autostart();
}

SensorServerNode::CallbackReturn SensorServerNode::on_configure(const State&) {
  socket_.start([this] { return sensor_server::path(orientation_); }, [this] {
    read_messages();
    imu_there_ = false;
  });
  if (enable_gps_) switch_gps(true);
  return CallbackReturn::SUCCESS;
}

SensorServerNode::CallbackReturn SensorServerNode::on_activate(const State&) {
  if (there()) return CallbackReturn::SUCCESS;
  set_reason(trouble());
  return CallbackReturn::FAILURE;  // active when data comes
}

SensorServerNode::CallbackReturn SensorServerNode::on_cleanup(const State&) {
  switch_gps(false);
  socket_.stop();
  return CallbackReturn::SUCCESS;
}

std::string SensorServerNode::trouble() const {
  const std::string why = socket_.trouble();
  return !why.empty() ? why : socket_.is_connected() ? "connected, waiting for data" : "connecting";
}

void SensorServerNode::came(std::atomic<bool>& stream) {
  if (stream.exchange(true)) return;
  follow_device(true, "data comes");  // here, not in the timer: the first message goes out too
}

SensorServerNode::~SensorServerNode() {
  shutdown();  // the closed connection is no fault to report: on_cleanup closes it after the timers have ended
}

void SensorServerNode::switch_gps(bool on) {
  std::lock_guard<std::mutex> one(gps_mutex_);
  if (!on) return gps_socket_.stop();
  {
    std::lock_guard<std::mutex> lock(mutex_);
    counts_.gps_at = now();
  }
  gps_socket_.start([] { return std::string(sensor_server::kGpsPath); }, [this] {
    read_fixes();
    gps_there_ = false;
  });
}

void SensorServerNode::read_fixes() {
  std::string message;
  while (gps_socket_.read(message)) {
    came(gps_there_);
    const double arrived = now();
    auto fix = sensor_server::parse_gps(message);
    {
      std::lock_guard<std::mutex> lock(mutex_);
      if (fix) {
        ++counts_.gps;
        counts_.gps_at = arrived;
      } else {
        ++counts_.bad;
      }
    }
    if (!fix) continue;
    fix->header.stamp = fix->header.stamp > 0.0 ? gps_clock_.to_local(fix->header.stamp, arrived) : arrived;
    fix->header.frame_id = gps_frame_;
    publish(gps_topic_, std::move(*fix), srf_engine::QOS_SENSOR_DATA);
  }
}

void SensorServerNode::read_messages() {
  sensor_server::ImuAssembler assembler(orientation_);
  std::string message;
  while (socket_.read(message)) {
    came(imu_there_);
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
  const double stamp = reading->sensor == Sensor::Gyroscope ? clock_.to_local(reading->stamp, arrived) : 0.0;
  auto complete = assembler.add(*reading, stamp);
  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (reading->sensor == Sensor::Gyroscope) counts_.clock_offset = stamp - reading->stamp;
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
  const bool gps = enable_gps_;
  add("gps_rate", gps ? fixed(elapsed > 0.0 ? static_cast<double>(counts.gps - reported_.gps) / elapsed : 0.0, 1) : "off");
  if (enabled) {
    add("orientation", orientation ? "on" : "none");  // none = the phone has no rotation vector
    if (const double newest = *std::max_element(counts.at.begin(), counts.at.end()); newest >= 0.0) add("sample_age", fixed(time - newest));
    if (missing.empty()) {
      add("angular_speed", fixed(counts.angular_speed * 180.0 / std::numbers::pi));  // deg/s
      add("acceleration", fixed(counts.acceleration));                               // m/s²
    }
  }
  add("bad_messages", std::to_string(counts.bad));
  if (counts.clock_offset) add("clock_offset", fixed(*counts.clock_offset, 6));  // s: stamp - clock_offset = the phone's own time

  status.level = 1;
  const bool flowing = connected && enabled && missing.empty();
  if (!connected) {
    status.level = 2;
    status.message = socket_.trouble();
    if (status.message.empty()) status.message = "connecting";
  } else if (!enabled && !gps) {
    status.level = 0;
    status.message = "connected, everything is off";
  } else if (counts.bad != reported_.bad) {
    status.message = "messages with an unexpected form are dropped (bad_messages)";
  } else if (enabled && !missing.empty()) {
    status.message = "connected, but no " + missing + " data - stop and start the server in the app";
  } else if (steady_ && flowing && rate < kSlow) {
    status.message = "only " + fixed(rate, 0) + " Hz - set Sampling Rate to 5000 in the app's settings, then stop and start its server";
  } else if (gps && !gps_socket_.is_connected() && !gps_socket_.trouble().empty()) {  // e.g. the app may not read the location
    status.message = "connected, but no gps - " + gps_socket_.trouble();
  } else if (gps && time - counts.gps_at > data_timeout_.value() + kGpsPause) {
    status.message = "connected, but no gps fix - turn the phone's location on; indoors there may be none";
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
