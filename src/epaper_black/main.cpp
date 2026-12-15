// ePaper border test.
//
// The panel has a thin border round its active pixels that the image cannot
// reach; the controller drives it separately with the "border waveform"
// (SSD1680 command 0x3C). GxEPD2 sets it to 0x05, which drives it WHITE.
//
// This fills the screen black and shows one border setting at a time, with
// its value in white in the middle of the screen. Press the button for the
// next setting; hold it (1 s) to go back one. Note which value(s) make the
// border round the window black.
//
// Flash lamp_v2 again over USB to return to the lamp.

#include <Arduino.h>
#include <GxEPD2_BW.h>
#include <Fonts/FreeSerif12pt7b.h>

// Subclass only to reach the driver's protected command writer.
class BorderPanel : public GxEPD2_213_GDEY0213B74 {
 public:
  using GxEPD2_213_GDEY0213B74::GxEPD2_213_GDEY0213B74;
  void setBorder(uint8_t v) {
    _writeCommand(0x3C);
    _writeData(v);
  }
};

GxEPD2_BW<BorderPanel, BorderPanel::HEIGHT> display(BorderPanel(D1, D3, D0, D5));

// 0x05 first: the current (white) setting, for comparison.
static const uint8_t VALUES[] = {0x05, 0x04, 0x00, 0x01, 0x02, 0x03, 0x06, 0x07,
                                 0x40, 0x50, 0x60, 0x70, 0x80, 0xC0};
static const size_t COUNT = sizeof(VALUES) / sizeof(VALUES[0]);

static void drawBlack(const char* label) {
  display.setFullWindow();
  display.firstPage();
  do {
    display.fillScreen(GxEPD_BLACK);
    display.setFont(&FreeSerif12pt7b);
    display.setTextColor(GxEPD_WHITE);
    int16_t x, y; uint16_t w, h;
    display.getTextBounds(label, 0, 0, &x, &y, &w, &h);
    display.setCursor((display.width() - w) / 2 - x, (display.height() - h) / 2 - y);
    display.print(label);
  } while (display.nextPage());
}

static const uint8_t BUTTON_GPIO = D2;
static const uint32_t HOLD_MS = 1000;
static size_t current = 0;

static void showCurrent() {
  char label[32];
  snprintf(label, sizeof(label), "Border 0x%02X  (%u/%u)", VALUES[current],
           (unsigned)current + 1, (unsigned)COUNT);
  // Set the border, then redraw: init is already done and the panel is not
  // hibernated, so the driver does not reset 0x3C before this update.
  display.epd2.setBorder(VALUES[current]);
  drawBlack(label);
  Serial.println(label);
}

// Polled button with a 40 ms debounce: 1 = short press (on release),
// 2 = hold (fires once at HOLD_MS), 0 = nothing.
static int pollButton() {
  static bool down = false, holdFired = false;
  static uint32_t changedAt = 0, downAt = 0;
  static int lastRaw = HIGH;
  const int raw = digitalRead(BUTTON_GPIO);
  const uint32_t now = millis();
  if (raw != lastRaw) { lastRaw = raw; changedAt = now; }
  if (now - changedAt < 40) return 0;
  if (!down && raw == LOW) { down = true; holdFired = false; downAt = now; }
  if (down && raw == LOW && !holdFired && now - downAt >= HOLD_MS) { holdFired = true; return 2; }
  if (down && raw == HIGH) { down = false; return holdFired ? 0 : 1; }
  return 0;
}

void setup() {
  Serial.begin(115200);
  pinMode(BUTTON_GPIO, INPUT_PULLUP);
  display.init(115200);
  display.setRotation(1);
  drawBlack("starting");   // first full update also completes the panel init
  showCurrent();
}

void loop() {
  const int b = pollButton();
  if (b == 1) {
    current = (current + 1) % COUNT;
    showCurrent();
  } else if (b == 2) {
    current = (current + COUNT - 1) % COUNT;
    showCurrent();
  }
  delay(5);
}
