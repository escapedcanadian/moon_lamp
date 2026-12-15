#ifndef SETTINGS_H
#define SETTINGS_H

#include <Arduino.h>

// ---------------------------------------------------------------------------
// WiFi credentials and the ipgeolocation API key.
//
// These live in the ESP32's NVS (settings flash), which over-the-air updates
// never touch, so the firmware published on GitHub carries no secrets.
//
// To store them: create src/lamp_v2/secrets.h from secrets.example.h (it is
// git-ignored) and flash ONE build over USB. At boot that build copies the
// values into NVS. Every later build - including the public releases built by
// GitHub Actions, which have no secrets.h - just reads them back.
//
// The display style is stored the same way, from the optional
// SECRET_DARK_BACKGROUND in secrets.h (1 = white on black, 0 = black on
// white). If it has never been stored the lamp uses white on black.
// ---------------------------------------------------------------------------

struct LampSettings {
  char wifiSsid[33];
  char wifiPassword[65];
  char ipgeoKey[65];
  // Display style: true = white on black (the default), false = black on white.
  bool darkBackground;
};

extern LampSettings settings;

// Load settings from NVS, first saving any values compiled in from secrets.h.
// Returns false if the WiFi SSID is still missing afterwards.
bool settingsBegin();

#endif // SETTINGS_H
