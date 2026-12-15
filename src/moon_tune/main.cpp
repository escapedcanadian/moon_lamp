// Brightness tuning for the moon lamp.
//
// Shows a phase in plain moonlight white using the lamp's own moon_leds.cpp,
// and takes commands over USB serial to change the levels live:
//
//   m <0-1>      master brightness            e.g.  m 1
//   a..f <0-1>   trim for one section         e.g.  e 0.3
//                  a  waxing crescent ring (12-14)
//                  b  first-quarter half   (8-11)
//                  c  last-quarter half    (4-7)
//                  d  waning crescent ring (1-3)
//                  e  waning crescent tops (15-16)
//                  f  waxing crescent tops (17-18)
//   p <0-7>      show a phase: 0 new, 1 waxing crescent, 2 first quarter,
//                3 waxing gibbous, 4 full (start), 5 waning gibbous,
//                6 last quarter, 7 waning crescent
//   s            print the current values, ready to paste into moon_leds.cpp
//
// The button steps to the next phase. Copy the final values into
// MOON_MASTER_BRIGHTNESS and MOON_BANK_TRIM in moon_leds.cpp.

#include <Arduino.h>

#include "moon_leds.h"
#include "moon_phase.h"

static const uint8_t BUTTON_GPIO = D2;
static MoonPhase phase = FULL_MOON;

static const char* PHASE_NAMES[] = {
  "new moon", "waxing crescent", "first quarter", "waxing gibbous",
  "full moon", "waning gibbous", "last quarter", "waning crescent"};

static void show() {
  moonLedsApply(phase, false, 0);   // plain moonlight white
  moonLedsSetEnabled(true);
}

static void printValues() {
  Serial.printf("phase %d (%s)\n", (int)phase, PHASE_NAMES[phase]);
  Serial.printf("static float MOON_MASTER_BRIGHTNESS = %.2ff;\n", moonLedsMaster());
  Serial.print("//                                  A      B      C      D      E      F\n");
  Serial.print("static float MOON_BANK_TRIM[MOON_BANK_COUNT] = {\n                                ");
  for (uint8_t b = 0; b < 6; b++) {
    Serial.printf(" %.2ff%s", moonLedsBankTrim(b), b < 5 ? "," : " };\n");
  }
}

static void handle(const String& line) {
  if (line.length() == 0) return;
  const char cmd = tolower(line[0]);
  const float v = line.substring(1).toFloat();

  if (cmd == 'm') {
    moonLedsSetMaster(v);
  } else if (cmd >= 'a' && cmd <= 'f') {
    moonLedsSetBankTrim(cmd - 'a', v);
  } else if (cmd == 'p') {
    const int p = line.substring(1).toInt();
    if (p >= 0 && p <= 7) { phase = (MoonPhase)p; show(); }
  } else if (cmd != 's') {
    Serial.println("? commands: m a b c d e f <0-1>, p <0-7>, s");
    return;
  }
  printValues();
}

void setup() {
  Serial.begin(115200);
  pinMode(BUTTON_GPIO, INPUT_PULLUP);
  moonLedsBegin();
  show();
  delay(500);
  Serial.println("\nMoon tune ready");
  printValues();
}

void loop() {
  static String line;
  while (Serial.available()) {
    const char c = Serial.read();
    if (c == '\n' || c == '\r') { handle(line); line = ""; }
    else line += c;
  }

  // Button: next phase (simple 40 ms debounce, acts on press).
  static int last = HIGH;
  static uint32_t changedAt = 0;
  static bool down = false;
  const int raw = digitalRead(BUTTON_GPIO);
  if (raw != last) { last = raw; changedAt = millis(); }
  if (millis() - changedAt > 40) {
    if (!down && raw == LOW) {
      down = true;
      phase = (MoonPhase)((phase + 1) % 8);
      show();
      printValues();
    } else if (down && raw == HIGH) {
      down = false;
    }
  }
  delay(2);
}
