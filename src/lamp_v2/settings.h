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
// ---------------------------------------------------------------------------

struct LampSettings {
  char wifiSsid[33];
  char wifiPassword[65];
  char ipgeoKey[65];
};

extern LampSettings settings;

// Load settings from NVS, first saving any values compiled in from secrets.h.
// Returns false if the WiFi SSID is still missing afterwards.
bool settingsBegin();

#endif // SETTINGS_H
