#pragma once
// Android 진단 항목 → 화면 줄: IMU 초당 횟수 · 도는 빠르기 · 가속도 · 깨진 메시지 · 값 나이.
#include <utility>

#include "srf_engine/msgs.hpp"
#include "srf_viz/core/presentation/line.hpp"

namespace android_srf::viz {

class AndroidReport {
 public:
  explicit AndroidReport(srf_engine::msgs::DiagnosticStatus status) : status_(std::move(status)) {}
  // 첫 줄 = 이름 · 메시지 (수준 색), 그다음 값 줄들
  [[nodiscard]] srf_viz::core::Lines lines() const;

 private:
  srf_engine::msgs::DiagnosticStatus status_;
};

}  // namespace android_srf::viz
