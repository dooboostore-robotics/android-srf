#pragma once

#include <QString>

#include <array>
#include <cstddef>
#include <memory>
#include <string>

#include "srf_engine/msgs.hpp"
#include "srf_engine/topic/subscription.hpp"
#include "srf_viz/qt/viz_plugin.hpp"

class QDockWidget;
class QLabel;
class QPushButton;
class QTimer;
class QWidget;

namespace srf_viz::qt {
class AttitudeView;
class TimeChartView;
class TopicPicker;
}  // namespace srf_viz::qt

namespace android_srf::viz {

// Android for the Qt viewer (SensorServerNode).
//   Main tab "Android": graphs of the IMU (imu_topic: acceleration, turning speed, orientation), of the GPS error (gps_topic, once there is a
//     fix) and of how often each arrives,
//     the phone's attitude.
//   Right dock "Android": the diagnostics status — level, message, rates, orientation, turning speed, acceleration, bad messages, sample
//     age, clock offset, position — then the topics to
//     read and one on/off button per kind of data (the node's enable_* parameters).
// Works from a remote viewer. status_name is the node's diagnostics_name ("Android"), node its name.
class AndroidQtPlugin final : public srf_viz::qt::VizPlugin {
 public:
  explicit AndroidQtPlugin(std::string status_name = "Android", std::string node = "sensor_server", std::string imu_topic = "imu/data", std::string gps_topic = "gps/fix");
  void initialize(srf_viz::qt::VizHost& host) override;
  void shutdown() override;

 private:
  struct State;
  void add_dock();
  void add_tab();
  void listen_imu(const std::string& topic);
  void listen_gps(const std::string& topic);
  void refresh();      // the dock
  void refresh_tab();  // the tab, more often
  void toggle(std::size_t stream);

  std::string status_name_;
  std::string node_;
  std::string imu_topic_;  // what the app gave; the dock's pickers may choose others
  std::string gps_topic_;
  srf_viz::qt::VizHost* host_ = nullptr;
  std::shared_ptr<State> state_;
  srf_engine::Subscription<srf_engine::msgs::Imu> imu_;
  srf_engine::Subscription<srf_engine::msgs::NavSatFix> gps_;
  srf_viz::qt::TopicPicker* imu_picker_ = nullptr;
  srf_viz::qt::TopicPicker* gps_picker_ = nullptr;
  std::string focus_;  // the robot shown
  QDockWidget* dock_ = nullptr;
  QTimer* timer_ = nullptr;
  QLabel* status_ = nullptr;
  std::array<QLabel*, 2> rates_{};         // core/android_report.hpp kStreams
  std::array<QPushButton*, 2> buttons_{};  // the same
  QLabel* orientation_ = nullptr;
  QLabel* turning_ = nullptr;
  QLabel* acceleration_ = nullptr;
  QLabel* bad_ = nullptr;
  QLabel* age_ = nullptr;
  QLabel* clock_ = nullptr;
  QLabel* position_ = nullptr;
  QWidget* tab_ = nullptr;
  QTimer* tab_timer_ = nullptr;
  QLabel* now_ = nullptr;
  srf_viz::qt::TimeChartView* chart_ = nullptr;
  srf_viz::qt::AttitudeView* attitude_ = nullptr;
};

// Adds the plugin as "android" (select it with --plugins …,android).
void register_qt_plugin(srf_viz::qt::VizPluginRegistry& registry, std::string status_name = "Android", std::string node = "sensor_server",
                        std::string imu_topic = "imu/data", std::string gps_topic = "gps/fix");

}  // namespace android_srf::viz
