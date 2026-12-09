#ifndef MOON_PHASE_H
#define MOON_PHASE_H

// The phase vocabulary, shared by the display code in main.cpp and the LED ring
// in moon_leds.*. It lives here rather than in main.cpp so there is exactly one
// definition - moon_leds.h used to carry a second, near-identical enum of its
// own, which could not be included alongside this one.
//
// The order matters: moon_leds.cpp indexes its per-phase bank table with these
// values, so new entries must be appended, never inserted.
enum MoonPhase {
  NEW_MOON,
  WAXING_CRESCENT,
  FIRST_QUARTER,
  WAXING_GIBBOUS,
  FULL_MOON,
  WANING_GIBBOUS,
  LAST_QUARTER,
  WANING_CRESCENT,
  UNRECOGNIZED
};

#endif // MOON_PHASE_H
