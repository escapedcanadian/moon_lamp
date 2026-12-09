#ifndef MOON_LEDS_H
#define MOON_LEDS_H

#include <Arduino.h>
#include "moon_phase.h"

// ---------------------------------------------------------------------------
// Moon phase LED ring - 16 x WS2812B on one data line, grouped into 4 banks.
//
// Replaces the original four-chamber scheme, which drove D9/D7/D4/D6 as plain
// on/off outputs. Only D4 is used now; D9, D7 and D6 are free.
//
// Physical LED numbering is 1-based, matching the labels on the build. The ring
// wraps, so bank D spans the 16 -> 1 seam. The strip is wired the reverse of the
// original plan, so the waxing banks sit at the high numbers.
//
//   Bank A  12,13,14,15    waxing crescent
//   Bank B   8, 9,10,11    joins A to make the first quarter
//   Bank C   4, 5, 6, 7    joins D to make the last quarter
//   Bank D  16, 1, 2, 3    waning crescent
//
// Brightness trims - per bank, plus a per-LED set where 15 and 16 have their
// own constants - are at the top of moon_leds.cpp.
// ---------------------------------------------------------------------------

// Call once, from initGPIOPins().
void moonLedsBegin();

// Light the ring for a phase. With tinted false it shows plain moonlight white;
// with tinted true it uses rgb (0xRRGGBB, e.g. the Harvest Moon's orange from
// moon_table.json) at full strength in place of white. Which phases get a
// colour is decided by the caller.
void moonLedsApply(MoonPhase phase, bool tinted, uint32_t rgb);

// Master on/off for the lamp button. The module remembers the last phase it was
// given, so toggling back on restores the right picture with no recomputation
// and no API call.
void moonLedsSetEnabled(bool enabled);
bool moonLedsEnabled();

// Light the whole ring in the press-confirmation colour for ms milliseconds,
// then restore whatever it should be showing. Blocking.
void moonLedsFlash(uint16_t ms);

// Dump the ring's current state to Serial: lamp on/off, phase, tint, and
// exactly which physical LED numbers are lit. Useful for confirming the bank
// mapping against the model without a multimeter.
void moonLedsLogState();

// Blank the strip now, without touching the enabled flag.
void moonLedsAllOff();

// Walks all phases so the bank and per-LED trims can be matched to the model.
// Blocking - call from setup() while calibrating, then remove.
void moonLedsCalibrationSweep(uint16_t msPerPhase);

#endif // MOON_LEDS_H
