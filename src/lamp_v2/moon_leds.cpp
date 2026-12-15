#include "moon_leds.h"

#include <FastLED.h>
#include <math.h>

// ===========================================================================
// TUNABLES - everything you are likely to touch lives in this block.
// ===========================================================================

// Data pin. D4 on the XIAO ESP32-S3 == GPIO5, through a 330R series resistor.
// The ring runs ~0.8 V below 5 V (diode in its supply) so that a 3.3 V data
// signal is a valid logic high. Must be a literal for FastLED's template.
#define MOON_LED_PIN 5

// A 14-LED ring (1-14) under the model, then four LEDs (15-18) set into the top
// of the two crescents, all on one data chain. This must count every LED: any
// past the count get no data at all.
#define MOON_LED_COUNT 18
#define MOON_BANK_COUNT 6
#define MOON_BANK_SIZE  4   // most LEDs in one bank; unused slots are 0

// Overall ceiling, 0.0 - 1.0, applied on top of every other trim.
// At 1.0 a full moon in white draws roughly 18 x 50 mA = 0.9 A, more than a
// USB 2.0 port gives; run from the external 5 V supply at high settings.
static float MOON_MASTER_BRIGHTNESS = 1.00f;

// Perceptual curve. 1.0 = raw linear (harsh), 2.2 = standard gamma.
// Higher looks smoother when dim but eats 8-bit resolution.
static const float MOON_GAMMA = 2.2f;

// Base colour of moonlight. Straight RGB(255,255,255) on a WS2812B reads cold
// and blue; this is a warm white. Tune against the diffuser.
static const CRGB MOON_WHITE = CRGB(255, 214, 170);

// --- Bank trims -----------------------------------------------------------
// Multiplier per bank, to even out the cavities. 1.0 = no change. The top LEDs
// (E, F) sit close to the model's edge and read much brighter, so they run
// lower. Tuned by eye on the model with the moon_tune program (2026-12-15);
// re-tune there and copy its values here.
//                                  A      B      C      D      E      F
static float MOON_BANK_TRIM[MOON_BANK_COUNT] = {
                                 1.00f, 1.00f, 1.00f, 1.00f, 0.35f, 0.35f };

// --- Per-LED trims --------------------------------------------------------
// Indexed by physical LED number (1-18), multiplying on top of the bank trim,
// for evening out a single cavity. All 1.0 for now.
static float MOON_LED_TRIM[MOON_LED_COUNT] = {
  /*  1 */ 1.00f, /*  2 */ 1.00f, /*  3 */ 1.00f, /*  4 */ 1.00f,
  /*  5 */ 1.00f, /*  6 */ 1.00f, /*  7 */ 1.00f, /*  8 */ 1.00f,
  /*  9 */ 1.00f, /* 10 */ 1.00f, /* 11 */ 1.00f, /* 12 */ 1.00f,
  /* 13 */ 1.00f, /* 14 */ 1.00f,
  /* 15 */ 1.00f, /* 16 */ 1.00f,   // top of the waning crescent
  /* 17 */ 1.00f, /* 18 */ 1.00f    // top of the waxing crescent
};

// Moon colours (Harvest orange and so on) are no longer set here. They come
// from the "colours" section of moon_table.json, are applied at full strength,
// and main.cpp decides which phases use them.

// Colour of the confirmation flash shown on every button press. Kept dim: it
// only has to say "press received", which matters most at a new moon, when the
// lamp switching on otherwise shows nothing at all.
static const CRGB MOON_PRESS_FLASH = CRGB(0, 80, 0);

// Bank membership, in LED numbers counted from 1 along the data chain; 0 marks
// an unused slot. Confirmed on the model with the crescent_test program.
static const uint8_t MOON_BANKS[MOON_BANK_COUNT][MOON_BANK_SIZE] = {
  { 12, 13, 14,  0 },   // A - waxing crescent (ring)
  {  8,  9, 10, 11 },   // B - completes the first quarter
  {  4,  5,  6,  7 },   // C - completes the last quarter
  {  1,  2,  3,  0 },   // D - waning crescent (ring)
  { 15, 16,  0,  0 },   // E - top of the waning crescent: lit whenever D is
  { 17, 18,  0,  0 }    // F - top of the waxing crescent: lit whenever A is
};

// Level per bank for each phase, 0.0 - 1.0. Indexed by MoonPhase, so this must
// stay in step with the enum in moon_phase.h. Discrete on/off, matching the
// original four-chamber logic exactly, but fractional values work if a softer
// terminator is ever wanted.
//
// E and F are LEDs set into the top of the two crescent sections, because light
// from the ring below cannot bend around the diffuser to reach them. So each is
// a copy of its crescent's column: E = D (waning), F = A (waxing). Keep them in
// step if A or D ever change.
//                                              A      B      C      D      E      F
static const float MOON_PHASE_LEVELS[UNRECOGNIZED + 1][MOON_BANK_COUNT] = {
  /* NEW_MOON        */                      { 0.00f, 0.00f, 0.00f, 0.00f, 0.00f, 0.00f },
  /* WAXING_CRESCENT */                      { 1.00f, 0.00f, 0.00f, 0.00f, 0.00f, 1.00f },
  /* FIRST_QUARTER   */                      { 1.00f, 1.00f, 0.00f, 0.00f, 0.00f, 1.00f },
  /* WAXING_GIBBOUS  */                      { 1.00f, 1.00f, 1.00f, 0.00f, 0.00f, 1.00f },
  /* FULL_MOON       */                      { 1.00f, 1.00f, 1.00f, 1.00f, 1.00f, 1.00f },
  /* WANING_GIBBOUS  */                      { 0.00f, 1.00f, 1.00f, 1.00f, 1.00f, 0.00f },
  /* LAST_QUARTER    */                      { 0.00f, 0.00f, 1.00f, 1.00f, 1.00f, 0.00f },
  /* WANING_CRESCENT */                      { 0.00f, 0.00f, 0.00f, 1.00f, 1.00f, 0.00f },
  /* UNRECOGNIZED    */                      { 0.00f, 0.00f, 0.00f, 0.00f, 0.00f, 0.00f }
};

// ===========================================================================

static CRGB leds[MOON_LED_COUNT];
static bool moonLedsReady = false;

// Master on/off plus the last state we were told to show, so the button can
// blank and restore the ring without the caller recomputing anything.
static bool      moonEnabled   = false;   // lamp starts off, as it always did
static MoonPhase moonLastPhase = NEW_MOON;
static bool      moonLastTinted = false;  // false = plain MOON_WHITE
static CRGB      moonLastTint   = CRGB::Black;

// Scale a colour by a 0-1 level. Gamma is applied to the level only, so the hue
// is preserved rather than drifting warm as it dims.
static CRGB moonScale(const CRGB &base, float level) {
  if (level <= 0.0f) return CRGB::Black;
  if (level > 1.0f)  level = 1.0f;
  const float g = powf(level, MOON_GAMMA);
  return CRGB((uint8_t)lroundf(base.r * g),
              (uint8_t)lroundf(base.g * g),
              (uint8_t)lroundf(base.b * g));
}

// Paint whatever state we are holding. Blanks the ring when the lamp is off but
// keeps the remembered phase, so switching back on is instant.
static void moonRender() {
  if (!moonLedsReady) return;

  fill_solid(leds, MOON_LED_COUNT, CRGB::Black);

  if (moonEnabled) {
    const CRGB colour = moonLastTinted ? moonLastTint : MOON_WHITE;

    for (uint8_t b = 0; b < MOON_BANK_COUNT; b++) {
      const float bankLevel = MOON_PHASE_LEVELS[moonLastPhase][b]
                            * MOON_BANK_TRIM[b]
                            * MOON_MASTER_BRIGHTNESS;
      if (bankLevel <= 0.0f) continue;

      for (uint8_t i = 0; i < MOON_BANK_SIZE; i++) {
        const uint8_t physical = MOON_BANKS[b][i];      // 1-based
        if (physical == 0) continue;                     // unused slot
        const uint8_t idx      = physical - 1;          // FastLED is 0-based
        leds[idx] = moonScale(colour, bankLevel * MOON_LED_TRIM[idx]);
      }
    }
  }

  FastLED.show();
}

void moonLedsBegin() {
  FastLED.addLeds<WS2812B, MOON_LED_PIN, GRB>(leds, MOON_LED_COUNT);

  // All scaling is done in software so each bank can differ; leave FastLED's
  // global brightness wide open.
  FastLED.setBrightness(255);

  // Temporal dithering needs show() to be called continuously. This firmware
  // updates on a button press or a date rollover and blocks in between, so
  // dithering would only produce inconsistent output.
  FastLED.setDither(DISABLE_DITHER);

  moonLedsReady = true;
  moonLedsAllOff();
}

void moonLedsAllOff() {
  if (!moonLedsReady) return;
  fill_solid(leds, MOON_LED_COUNT, CRGB::Black);
  FastLED.show();
}

void moonLedsLogState() {
  Serial.printf("LED ring: lamp %s, phase %d", moonEnabled ? "ON" : "off",
                (int)moonLastPhase);
  if (moonLastTinted) {
    Serial.printf(", colour #%02X%02X%02X", moonLastTint.r, moonLastTint.g, moonLastTint.b);
  } else {
    Serial.print(", moonlight white");
  }
  Serial.println();

  if (!moonLedsReady) {
    Serial.println("  WARNING: moonLedsBegin() has not run - nothing can light");
    return;
  }

  uint8_t lit = 0;
  int8_t  firstLit = -1;
  Serial.print("  lit LEDs:");
  for (uint8_t i = 0; i < MOON_LED_COUNT; i++) {
    if (leds[i].r || leds[i].g || leds[i].b) {
      Serial.printf(" %d", i + 1);
      if (firstLit < 0) firstLit = (int8_t)i;
      lit++;
    }
  }
  if (lit == 0) Serial.print(" none");
  Serial.println();

  if (firstLit >= 0) {
    Serial.printf("  %d of %d lit, colour rgb(%d,%d,%d)\n", lit, MOON_LED_COUNT,
                  leds[firstLit].r, leds[firstLit].g, leds[firstLit].b);
  } else {
    Serial.printf("  0 of %d lit (phase pattern is all-off, or lamp is off)\n",
                  MOON_LED_COUNT);
  }
}

void moonLedsApply(MoonPhase phase, bool tinted, uint32_t rgb) {
  if (phase < 0 || phase > UNRECOGNIZED) phase = UNRECOGNIZED;

  // Remember it even while the lamp is off or the strip is not up yet, so the
  // next render shows the right thing.
  moonLastPhase  = phase;
  moonLastTinted = tinted;
  moonLastTint   = CRGB((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF);

  moonRender();
}

void moonLedsSetEnabled(bool enabled) {
  if (enabled == moonEnabled) return;
  moonEnabled = enabled;
  moonRender();
}

bool moonLedsEnabled() {
  return moonEnabled;
}

void moonLedsFlash(uint16_t ms) {
  if (!moonLedsReady) return;
  fill_solid(leds, MOON_LED_COUNT, MOON_PRESS_FLASH);
  FastLED.show();
  delay(ms);
  moonRender();   // back to the phase, or dark if the lamp is off
}

void moonLedsCalibrationSweep(uint16_t msPerPhase) {
  // Force the lamp on for the duration; this is a deliberate diagnostic and
  // should not silently do nothing because the lamp happens to be off.
  const bool wasEnabled = moonEnabled;
  moonEnabled = true;

  for (int p = NEW_MOON; p <= WANING_CRESCENT; p++) {
    Serial.printf("Calibration: phase %d\n", p);
    moonLastPhase  = (MoonPhase)p;
    moonLastTinted = false;   // plain moonlight, so the trims are judged on white
    moonRender();
    delay(msPerPhase);
  }

  moonEnabled = wasEnabled;
  moonRender();
}

static float clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }

void moonLedsSetMaster(float level) {
  MOON_MASTER_BRIGHTNESS = clamp01(level);
  moonRender();
}

float moonLedsMaster() { return MOON_MASTER_BRIGHTNESS; }

void moonLedsSetBankTrim(uint8_t bank, float trim) {
  if (bank >= MOON_BANK_COUNT) return;
  MOON_BANK_TRIM[bank] = clamp01(trim);
  moonRender();
}

float moonLedsBankTrim(uint8_t bank) {
  return bank < MOON_BANK_COUNT ? MOON_BANK_TRIM[bank] : 0.0f;
}
