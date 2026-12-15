// Crescent test: lights the two crescents in solid colours and holds.
//
// LED numbers here count from 1, along the data chain. 18 LEDs in all: a
// 14-LED ring (1-14) then four top LEDs (15-18), two per crescent.
//
//   waxing crescent  RED   - ring 12, 13, 14 + tops 17, 18
//   waning crescent  GREEN - ring  1,  2,  3 + tops 15, 16
//
// Expected on the four top LEDs, in chain order: 15 green, 16 green, 17 red,
// 18 red. Every LED of a crescent should show that crescent's colour, and
// the middle of the moon (4-11) stays dark.

#include <Arduino.h>
#include <FastLED.h>

#define LED_PIN   5    // D4 / GPIO5
#define LED_COUNT 18

static CRGB leds[LED_COUNT];

static const uint8_t WAXING[] = { 12, 13, 14, 17, 18 };   // counted from 1
static const uint8_t WANING[] = {  1,  2,  3, 15, 16 };   // counted from 1

void setup() {
  Serial.begin(115200);
  FastLED.addLeds<WS2812B, LED_PIN, GRB>(leds, LED_COUNT);
  FastLED.setBrightness(60);
  FastLED.setDither(DISABLE_DITHER);
  FastLED.clear();

  for (uint8_t n : WAXING) leds[n - 1] = CRGB::Red;     // FastLED counts from 0
  for (uint8_t n : WANING) leds[n - 1] = CRGB::Green;
  FastLED.show();

  delay(1000);
  Serial.println("Crescent test: waxing RED 12-14,17,18; waning GREEN 1-3,15,16");
}

void loop() {
  // Hold the picture. Re-send it now and then so any stray glitch is cleared.
  FastLED.show();
  delay(1000);
}
