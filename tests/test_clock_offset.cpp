#include "android_srf/clock_offset.hpp"
#include "test_framework.hpp"

SRF_TEST(clock_offset_follows_the_fastest_message) {
  android_srf::ClockOffset clock;
  CHECK_NEAR(1000.020, clock.to_local(5.00, 1000.020), 1e-9);  // 20 ms on the way
  CHECK_NEAR(1000.105, clock.to_local(5.10, 1000.105), 1e-9);  // 5 ms: a better look at the offset
  CHECK_NEAR(1000.205, clock.to_local(5.20, 1000.290), 1e-4);  // 90 ms late: the stamp does not move with it
  CHECK_NEAR(2000.0, clock.to_local(1.0, 2000.0), 1e-9);       // the phone was restarted
}
