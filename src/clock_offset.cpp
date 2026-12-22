#include "android_srf/clock_offset.hpp"

#include <algorithm>
#include <cmath>

namespace android_srf {

double ClockOffset::to_local(double phone_stamp, double now) {
  constexpr double kDrift = 1e-4;  // s per s
  constexpr double kJump = 1.0;    // s
  const double seen = now - phone_stamp;
  const bool steady = offset_ && std::abs(seen - *offset_) < kJump;
  offset_ = steady ? std::min(seen, *offset_ + kDrift * std::max(0.0, phone_stamp - last_)) : seen;
  last_ = phone_stamp;
  return phone_stamp + *offset_;
}

}  // namespace android_srf
