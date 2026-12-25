// Android 화면 시험: 진짜 diagnostics 토픽 → 화면 글, 다른 이름 항목은 무시
#include <chrono>
#include <thread>

#include "core/android_report.hpp"
#include "tui/android_plugin.hpp"
#include "srf_engine/context.hpp"
#include "srf_engine/msgs.hpp"
#include "srf_engine/node.hpp"
#include "srf_viz/tui/app.hpp"
#include "srf_viz/tui/testing/tui_driver.hpp"
#include "test_framework.hpp"

using namespace std::chrono_literals;
namespace msgs = srf_engine::msgs;

SRF_TEST(android_screen_shows_device_values) {
  srf_engine::Context context;
  srf_engine::Node robot(context, "robot", {{"node_diagnostics_period", 0.0}});
  srf_viz::tui::App app(context, {.title = "t"});
  app.install(std::make_unique<android_srf::viz::AndroidTuiPlugin>());
  srf_viz::tui::TuiDriver drive(app, 120, 30);

  drive.press("x");  // 탭 글자 = 바로 그 탭
  CHECK(drive.shows("Main › Android"));
  CHECK(drive.shows("Android: no data"));

  msgs::DiagnosticArray array;
  msgs::DiagnosticStatus other;  // 다른 장치 — 보이면 안 된다
  other.name = "Other";
  other.message = "SHOULD_NOT_SHOW";
  msgs::DiagnosticStatus status;
  status.name = "Android";
  status.level = 1;
  status.message = "warming up";
  status.values = {{"connected", "true"}, {"imu_rate", "199.8"}, {"orientation", "on"}, {"bad_messages", "2"}, {"sample_age", "0.010"}, {"angular_speed", "31.5"}, {"acceleration", "9.810"}};
  array.status = {other, status};
  for (int i = 0; i < 100 && !drive.shows("warming up"); ++i) {
    robot.publish(srf_engine::DIAGNOSTICS_TOPIC_NAME, array);
    std::this_thread::sleep_for(10ms);
    drive.draw();
  }
  CHECK(drive.shows("Android  warming up"));
  CHECK(drive.shows("IMU          199.8 Hz · with orientation"));
  CHECK(drive.shows("turning      31.5 °/s"));
  CHECK(drive.shows("acceleration 9.810 m/s²"));
  CHECK(drive.shows("bad messages 2"));
  CHECK(drive.shows("sample age   0.010 s · connected true"));
  CHECK(drive.shows("SHOULD_NOT_SHOW") == false);
}

SRF_TEST(android_screen_switches_a_topic_through_the_node_parameter) {
  srf_engine::Context context;
  srf_engine::Node phone(context, "sensor_server", {{"node_diagnostics_period", 0.0}});
  const auto imu = phone.declare_parameter<bool>("enable_imu", false);
  srf_viz::tui::App app(context, {.title = "t"});
  app.install(std::make_unique<android_srf::viz::AndroidTuiPlugin>());
  srf_viz::tui::TuiDriver drive(app, 120, 30);
  drive.press("x");
  CHECK(drive.shows("IMU: ○ off"));

  msgs::DiagnosticArray array;
  array.status.resize(1);
  array.status[0].name = "Android";
  const auto press_until = [&](const char* rate, const char* shown, bool expected) {
    array.status[0].values = {{"imu_rate", rate}};
    for (int i = 0; i < 100 && !drive.shows(shown); ++i) {
      phone.publish(srf_engine::DIAGNOSTICS_TOPIC_NAME, array);
      std::this_thread::sleep_for(10ms);
      drive.draw();
    }
    CHECK(drive.shows(shown));
    drive.press("1").press("enter");
    for (int i = 0; i < 100 && imu.value() != expected; ++i) std::this_thread::sleep_for(10ms);
    CHECK(imu.value() == expected);
    for (int i = 0; i < 20; ++i) std::this_thread::sleep_for(5ms), drive.draw();  // 처리 중 창이 닫힌다
  };
  press_until("off", "IMU: ○ off", true);
  press_until("200.0", "IMU: ● on", false);
}

SRF_TEST(android_tab_says_why_there_is_nothing_to_see) {
  using android_srf::viz::trouble;
  const auto has = [](const std::string& text, const char* what) { return text.find(what) != std::string::npos; };
  CHECK(has(trouble(std::nullopt, "Android", "sensor_server"), "sensor_server runs on the chosen robot"));
  msgs::DiagnosticStatus status;
  status.level = 2;
  status.message = "plug it in";
  status.values = {{"connected", "false"}};
  CHECK(has(trouble(status, "Android", "sensor_server"), "is not connected: plug it in"));
  status.values = {{"connected", "true"}, {"imu_rate", "off"}};
  CHECK(has(trouble(status, "Android", "sensor_server"), "with the imu button"));
  status.values[1].value = "0.0";
  CHECK(has(trouble(status, "Android", "sensor_server"), "plug it in"));  // the node's own words
  status.values[1].value = "99.8";
  CHECK(trouble(status, "Android", "sensor_server").empty());
}
