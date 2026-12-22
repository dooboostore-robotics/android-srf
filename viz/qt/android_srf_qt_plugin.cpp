#include "android_srf_qt_plugin.hpp"

#include <QDockWidget>
#include <QGridLayout>
#include <QLabel>
#include <QMainWindow>
#include <QPushButton>
#include <QStatusBar>
#include <QTimer>
#include <QWidget>

#include <chrono>
#include <map>
#include <mutex>
#include <optional>

#include "srf_engine/msgs.hpp"
#include "srf_engine/node.hpp"
#include "srf_viz/qt/viz_model.hpp"

namespace android_srf::viz {

namespace {

using Clock = std::chrono::steady_clock;
constexpr auto kNoData = std::chrono::seconds(3);

QString value(const std::map<std::string, std::string>& values, const std::string& key) {
  const auto found = values.find(key);
  return found == values.end() ? QString("-") : QString::fromStdString(found->second);
}

const char* level_color(int level) { return level <= 0 ? "#54d18c" : level == 1 ? "#ffb36b" : "#ff6b6b"; }

}  // namespace

// Written by the subscription callback (engine thread), read by the Qt timer.
struct AndroidQtPlugin::State {
  std::mutex mutex;
  std::optional<srf_engine::msgs::DiagnosticStatus> status;
  Clock::time_point at{};
};

AndroidQtPlugin::AndroidQtPlugin(std::string status_name, std::string node)
    : VizPlugin({"android", "Android", "1.0", {"diagnostics"}}),
      status_name_(std::move(status_name)),
      node_(std::move(node)),
      state_(std::make_shared<State>()) {}

void AndroidQtPlugin::toggle() {
  bool on = false;
  {
    std::lock_guard<std::mutex> lock(state_->mutex);
    if (state_->status)
      for (const auto& entry : state_->status->values)
        if (entry.key == "imu_rate") on = entry.value != "off";
  }
  std::string error;
  const bool ok = host_->model().set_parameters(node_, {{"enable_imu", srf_engine::ParamValue{!on}}}, error);
  host_->window().statusBar()->showMessage(
      QString("imu: %1").arg(ok ? QString(!on ? "on" : "off") : QString::fromStdString(error)), 4000);
}

void AndroidQtPlugin::initialize(srf_viz::qt::VizHost& host) {
  host_ = &host;
  host.model().node().subscribe<srf_engine::msgs::DiagnosticArray>(
      "diagnostics",
      [state = state_, name = status_name_, model = &host.model()](const srf_engine::msgs::DiagnosticArray& array) {
        if (!model->from_focus()) return;  // 로봇 여럿: 창 아래 "보는 로봇" 의 보드 · 장치만
        for (const auto& status : array.status) {
          if (status.name != name) continue;
          std::lock_guard<std::mutex> lock(state->mutex);
          state->status = status;
          state->at = Clock::now();
        }
      },
      srf_engine::QOS_DEFAULT);

  dock_ = new QDockWidget("Android", &host.window());
  dock_->setObjectName("androidDock");
  dock_->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea | Qt::BottomDockWidgetArea);
  dock_->setFeatures(QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable | QDockWidget::DockWidgetClosable);
  auto* panel = new QWidget(dock_);
  auto* grid = new QGridLayout(panel);
  grid->setContentsMargins(8, 8, 8, 8);
  grid->setHorizontalSpacing(8);
  grid->setVerticalSpacing(3);
  const auto add_row = [&](const char* label, QLabel*& target) {
    const int row = grid->rowCount();
    grid->addWidget(new QLabel(label, panel), row, 0);
    target = new QLabel("-", panel);
    target->setTextInteractionFlags(Qt::TextSelectableByMouse);
    grid->addWidget(target, row, 1);
  };
  add_row("status", status_);
  add_row("imu", imu_);
  add_row("orientation", orientation_);
  add_row("turning", turning_);
  add_row("acceleration", acceleration_);
  add_row("bad messages", bad_);
  add_row("sample age", age_);
  // The node's parameter; the state comes back with the next diagnostics (~1 s)
  button_ = new QPushButton("imu", panel);
  button_->setToolTip(QString("%1 parameter enable_imu").arg(QString::fromStdString(node_)));
  QObject::connect(button_, &QPushButton::clicked, dock_, [this] { toggle(); });
  grid->addWidget(button_, grid->rowCount(), 0, 1, 2);
  grid->setColumnStretch(1, 1);
  grid->setRowStretch(grid->rowCount(), 1);  // rows at the top, not spread over the dock
  dock_->setWidget(panel);
  host.add_dock(dock_, Qt::RightDockWidgetArea);

  timer_ = new QTimer(dock_);
  QObject::connect(timer_, &QTimer::timeout, dock_, [this] { refresh(); });
  timer_->start(200);
  refresh();
}

void AndroidQtPlugin::shutdown() {
  if (timer_ != nullptr) timer_->stop();
}

void AndroidQtPlugin::refresh() {
  std::optional<srf_engine::msgs::DiagnosticStatus> status;
  bool stale = true;
  {
    std::lock_guard<std::mutex> lock(state_->mutex);
    status = state_->status;
    stale = !status || Clock::now() - state_->at > kNoData;
  }
  if (stale) {
    status_->setText(QString("<span style='color:#8e9bb0'>no data (%1)</span>").arg(QString::fromStdString(status_name_).toHtmlEscaped()));
    for (QLabel* label : {imu_, orientation_, turning_, acceleration_, bad_, age_}) label->setText("-");
    return;
  }
  std::map<std::string, std::string> values;
  for (const auto& entry : status->values) values[entry.key] = entry.value;
  status_->setText(QString("<span style='color:%1'>%2</span>")
                       .arg(level_color(status->level), QString::fromStdString(status->message.empty() ? "-" : status->message).toHtmlEscaped()));
  const QString rate = value(values, "imu_rate");
  imu_->setText(rate == "off" ? rate : QString("<b>%1 Hz</b>").arg(rate));
  orientation_->setText(value(values, "orientation"));
  button_->setText(QString("imu %1").arg(rate == "off" ? "on" : "off"));
  turning_->setText(QString("<b>%1 °/s</b>").arg(value(values, "angular_speed")));
  acceleration_->setText(QString("<b>%1 m/s²</b>").arg(value(values, "acceleration")));
  bad_->setText(value(values, "bad_messages"));
  age_->setText(QString("%1 s · connected %2").arg(value(values, "sample_age"), value(values, "connected")));
}

void register_qt_plugin(srf_viz::qt::VizPluginRegistry& registry, std::string status_name, std::string node) {
  registry.add("android", [status_name, node] { return std::make_unique<AndroidQtPlugin>(status_name, node); });
}

}  // namespace android_srf::viz
