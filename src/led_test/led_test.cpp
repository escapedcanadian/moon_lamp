// WS2812B ring hardware test.
//
// Deliberately contains nothing else: no WiFi, no API, no ePaper, no button, no
// phase logic, no on/off state. If the ring does not light under this, the fault
// is the strip, its power, the level shifter, or the data wiring - not the lamp
// firmware.
//
// Brightness is held low on purpose so a marginal 5V supply cannot be what
// makes the test fail.

#include <Arduino.h>
#include <FastLED.h>

#define LED_PIN   5    // D4 / GPIO5, through 330R to the ring
#define LED_COUNT 18   // 14-LED ring + 4 crescent tops (15-18)

static CRGB leds[LED_COUNT];

void setup() {
  Serial.begin(115200);
  delay(3000);              // time to attach the monitor
  Serial.println();
  Serial.println("WS2812B ring test");
  Serial.printf("  %d LEDs on GPIO%d (D4)\n", LED_COUNT, LED_PIN);
  Serial.println("  brightness held at 40/255 to keep current low");

  FastLED.addLeds<WS2812B, LED_PIN, GRB>(leds, LED_COUNT);
  FastLED.setBrightness(40);
  FastLED.setDither(DISABLE_DITHER);
  FastLED.clear(true);
}

void loop() {
  // --- 1. Solid colours. Proves data reaches the strip at all, and confirms
  //        the colour order: if "RED" looks green, the order is not GRB.
  const CRGB  solids[] = { CRGB::Red, CRGB::Green, CRGB::Blue, CRGB::White };
  const char *names[]  = { "RED",     "GREEN",     "BLUE",     "WHITE"     };

  for (int i = 0; i < 4; i++) {
    Serial.printf("All %s\n", names[i]);
    fill_solid(leds, LED_COUNT, solids[i]);
    FastLED.show();
    delay(1500);
  }

  // --- 2. One at a time. Proves the count, shows which physical cavity each
  //        index lands in, and exposes any dead pixel (the chase stops there).
  //        The four crescent-top LEDs (15-18) are hidden inside the print, so
  //        they each stay lit for 3 s, in a different colour, to tell them
  //        apart: 15 red, 16 green (waning top), 17 blue, 18 white (waxing top).
  const CRGB topColour[4] = { CRGB::Red, CRGB::Green, CRGB::Blue, CRGB::White };
  Serial.printf("Chase, LED 1 -> %d\n", LED_COUNT);
  for (int i = 0; i < LED_COUNT; i++) {
    FastLED.clear();
    leds[i] = (i >= 14) ? topColour[i - 14] : CRGB::White;
    FastLED.show();
    Serial.printf("  LED %d\n", i + 1);
    delay(i >= 14 ? 3000 : 500);
  }

  // --- 3. The six banks, in the order the lamp uses them. Watch that each
  //        group matches the cavities you expect from moon_leds.h.
  //        0 marks an unused slot.
  const uint8_t banks[6][4] = {
    { 12, 13, 14,  0 },   // A - waxing crescent (ring)
    {  8,  9, 10, 11 },   // B
    {  4,  5,  6,  7 },   // C
    {  1,  2,  3,  0 },   // D - waning crescent (ring)
    { 15, 16,  0,  0 },   // E - top of waning crescent (with D)
    { 17, 18,  0,  0 }    // F - top of waxing crescent (with A)
  };
  const char bankName[6] = { 'A', 'B', 'C', 'D', 'E', 'F' };

  for (int b = 0; b < 6; b++) {
    Serial.printf("Bank %c\n", bankName[b]);
    FastLED.clear();
    for (int i = 0; i < 4; i++) {
      if (banks[b][i] != 0) leds[banks[b][i] - 1] = CRGB::White;
    }
    FastLED.show();
    delay(1200);
  }

  FastLED.clear(true);
  delay(1000);
}
