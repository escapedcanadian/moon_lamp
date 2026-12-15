#ifndef MOON_LEDS_H
#define MOON_LEDS_H

#include <Arduino.h>
#include "moon_phase.h"

// ---------------------------------------------------------------------------
// Moon phase LEDs - 18 x WS2812B on one data line (D4), grouped into 6 banks:
// a 14-LED ring under the model, then four LEDs set into the tops of the two
// crescents, where light from below cannot reach past the diffuser.
//
// LED numbers count from 1 along the data chain. The waxing banks sit at the
// high ring numbers.
//
//   Bank A  12,13,14       waxing crescent (ring)
//   Bank B   8, 9,10,11    joins A to make the first quarter
//   Bank C   4, 5, 6, 7    joins D to make the last quarter
//   Bank D   1, 2, 3       waning crescent (ring)
//   Bank E  15,16          top of the waning crescent - lit with D
//   Bank F  17,18          top of the waxing crescent - lit with A
//
// Brightness - master level, per-bank trims (the tops run lower) and per-LED
// trims - is at the top of moon_leds.cpp. Tune it with the moon_tune program.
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

// Live brightness tuning, for the moon_tune program. Changing a value redraws
// the ring at once. The lamp never calls these: its levels are the defaults
// at the top of moon_leds.cpp, where tuned values get copied.
//   bank: 0-5 = A (waxing ring), B (first-quarter half), C (last-quarter
//   half), D (waning ring), E (waning tops), F (waxing tops)
void  moonLedsSetMaster(float level);
float moonLedsMaster();
void  moonLedsSetBankTrim(uint8_t bank, float trim);
float moonLedsBankTrim(uint8_t bank);

#endif // MOON_LEDS_H
