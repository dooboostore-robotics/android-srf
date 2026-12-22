#pragma once

#include <optional>

namespace android_srf {

// Maps the phone's clock onto this computer's (s): transfer only ever adds delay, so the message that came fastest tells the
// offset. The offset may creep up by 0.1 ms per second (clock drift); a jump of more than 1 s starts over.
class ClockOffset {
 public:
  [[nodiscard]] double to_local(double phone_stamp, double now);

 private:
  std::optional<double> offset_;
  double last_ = 0.0;  // phone time of the last message
};

}  // namespace android_srf
