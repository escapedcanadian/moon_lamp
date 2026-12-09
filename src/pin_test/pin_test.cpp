// GPIO + level-shifter continuity test / pin sweep.
//
// No FastLED, no WS2812B protocol, no timing. Drives one pin at a time high for
// 2s then low, announcing each on serial, so a DC multimeter can follow it.
//
// It sweeps the four pins that used to be the chamber outputs - D4, D6, D7, D9 -
// because that is where a buffer input wire is most likely to have ended up when
// the four-wire scheme was replaced by the single data line on D4.
//
// HOW TO USE
//   Park the meter on 74AHCT125 pin 2 (1A), black lead on GND, and watch the
//   serial log. Whichever pin name is printed when the meter jumps to ~3.3V is
//   the pin your wire is actually on.
//
//   If NO pin makes pin 2 move, move the red lead to the XIAO pad itself:
//     pad swings, buffer pin 2 does not -> the wire or a solder joint
//     pad does not swing               -> wrong pad, or a damaged GPIO
//
// Expected, DC volts to GND:
//   buffer pin 2 (1A)   0V <-> ~3.3V
//   buffer pin 3 (1Y)   0V <-> ~4.8V   (only once pin 2 is swinging)
//
// Random LED flicker during this test is a GOOD sign - holding the line high for
// seconds is not valid protocol, but it means data is reaching the strip.
//
// XIAO ESP32-S3 pad order, for counting:
//   left  side, top (USB) down:  D0  D1  D2  D3  D4  D5  D6
//   right side, top (USB) down:  5V  GND 3V3 D10 D9  D8  D7

#include <Arduino.h>

struct Candidate { const char *name; uint8_t pin; };

// D4 is where the firmware expects the data line. The others are the old chamber
// pins, included so a misplaced wire shows up instead of having to be guessed.
static const Candidate CANDIDATES[] = {
  { "D4  (GPIO5)  <- expected data pin", 5  },
  { "D6  (GPIO43) old chamber 4",        43 },
  { "D7  (GPIO44) old chamber 2",        44 },
  { "D9  (GPIO8)  old chamber 1",        8  }
};
static const size_t CANDIDATE_COUNT = sizeof(CANDIDATES) / sizeof(CANDIDATES[0]);

void setup() {
  Serial.begin(115200);
  delay(3000);        // time to attach the monitor

  Serial.println();
  Serial.println("=== GPIO sweep: finding the buffer input wire ===");
  Serial.println();
  Serial.println("Park the DC meter on 74AHCT125 pin 2 (1A), black lead to GND.");
  Serial.println("Watch for ~3.3V and note which pin is named at that moment.");
  Serial.println();

  for (size_t i = 0; i < CANDIDATE_COUNT; i++) {
    pinMode(CANDIDATES[i].pin, OUTPUT);
    digitalWrite(CANDIDATES[i].pin, LOW);
  }
}

void loop() {
  for (size_t i = 0; i < CANDIDATE_COUNT; i++) {
    // Only one pin is ever high, so a reading is unambiguous.
    for (size_t j = 0; j < CANDIDATE_COUNT; j++) {
      digitalWrite(CANDIDATES[j].pin, LOW);
    }

    Serial.printf("HIGH on %s\n", CANDIDATES[i].name);
    digitalWrite(CANDIDATES[i].pin, HIGH);
    delay(2000);

    digitalWrite(CANDIDATES[i].pin, LOW);
    Serial.println("   ... all pins LOW");
    delay(1000);
  }

  Serial.println("--- sweep complete, repeating ---");
}
