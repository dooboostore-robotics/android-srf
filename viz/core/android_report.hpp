#pragma once
// Android 진단 항목 → 화면 줄: IMU 초당 횟수 · 도는 빠르기 · 가속도 · 깨진 메시지 · 값 나이.
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>

#include "srf_engine/msgs.hpp"
#include "srf_viz/core/presentation/line.hpp"

namespace android_srf::viz {

// 켜고 끌 수 있는 데이터: 진단 값 (초당 횟수, 끄면 "off") · 노드 파라미터 · 이름
struct Stream {
  const char* rate;
  const char* parameter;
  const char* label;
  const char* panel;    // 오른쪽 패널의 이름
  std::uint32_t color;  // 초당 횟수 그래프의 선 (0xRRGGBB)
};
inline constexpr std::array<Stream, 2> kStreams{{{"imu_rate", "enable_imu", "IMU", "imu", 0xcdd6e4}, {"gps_rate", "enable_gps", "GPS", "gps", 0x9ccc65}}};

class AndroidReport {
 public:
  explicit AndroidReport(srf_engine::msgs::DiagnosticStatus status) : status_(std::move(status)) {}
  // 첫 줄 = 이름 · 메시지 (수준 색), 그다음 값 줄들
  [[nodiscard]] srf_viz::core::Lines lines() const;

 private:
  srf_engine::msgs::DiagnosticStatus status_;
};

// 진단 값 하나 (없으면 fallback). Qt 가 쓴다: device_status.hpp 는 Qt 의 emit 매크로와 부딪쳐서 거기서 못 읽는다
[[nodiscard]] std::string value(const srf_engine::msgs::DiagnosticStatus& status, const char* key, const char* fallback = "-");

// 메인 탭 가운데의 글: 그래프에 값이 왜 없고 무엇을 하면 되는지 (웹의 AndroidPlugin.ts trouble 과 같은 글). 아무 일 없으면 빈 글. status = 3 초 안에 온 것
[[nodiscard]] std::string trouble(const std::optional<srf_engine::msgs::DiagnosticStatus>& status, const std::string& name, const std::string& node);

}  // namespace android_srf::viz
