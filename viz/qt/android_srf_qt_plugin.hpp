#pragma once

#include <memory>
#include <string>

#include "srf_viz/qt/viz_plugin.hpp"

class QDockWidget;
class QLabel;
class QPushButton;
class QTimer;

namespace android_srf::viz {

// Android dock for the Qt viewer: the phone's diagnostics status (SensorServerNode) — level, message, IMU rate,
// orientation, turning speed, acceleration, bad messages, sample age.
// An on/off button for the IMU sets the node's enable_imu parameter. Works from a remote viewer. status_name is the
// node's diagnostics_name ("Android"), node its name.
class AndroidQtPlugin final : public srf_viz::qt::VizPlugin {
 public:
  explicit AndroidQtPlugin(std::string status_name = "Android", std::string node = "sensor_server");
  void initialize(srf_viz::qt::VizHost& host) override;
  void shutdown() override;

 private:
  struct State;
  void refresh();
  void toggle();

  std::string status_name_;
  std::string node_;
  srf_viz::qt::VizHost* host_ = nullptr;
  std::shared_ptr<State> state_;
  QDockWidget* dock_ = nullptr;
  QTimer* timer_ = nullptr;
  QLabel* status_ = nullptr;
  QLabel* imu_ = nullptr;
  QLabel* orientation_ = nullptr;
  QPushButton* button_ = nullptr;
  QLabel* turning_ = nullptr;
  QLabel* acceleration_ = nullptr;
  QLabel* bad_ = nullptr;
  QLabel* age_ = nullptr;
};

// Adds the plugin as "android" (select it with --plugins …,android).
void register_qt_plugin(srf_viz::qt::VizPluginRegistry& registry, std::string status_name = "Android", std::string node = "sensor_server");

}  // namespace android_srf::viz
