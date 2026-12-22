#ifndef SETTINGS_H
#define SETTINGS_H

#include <Arduino.h>

// ---------------------------------------------------------------------------
// Lamp settings: WiFi credentials, the ipgeolocation API key, location, time
// zone, display style, LED brightness, the LED on/off schedule and automatic
// updates.
//
// These live in the ESP32's NVS (settings flash), which over-the-air updates
// never touch, so the firmware published on GitHub carries no secrets.
//
// They can be changed two ways:
//   - The settings page the lamp offers for 60 s at every start-up (portal.h).
//   - secrets.h (from secrets.example.h, git-ignored) in a USB-flashed build.
//     Its values are copied into NVS once, the first time that build boots -
//     not on every boot, so later changes made on the settings page stick.
// ---------------------------------------------------------------------------

struct LampSettings {
  char wifiSsid[33];
  char wifiPassword[65];
  char ipgeoKey[65];

  // Display style: true = white on black (the default), false = black on white.
  bool darkBackground;

  // Location, for the sun and moon rise and set times.
  float latitude;
  float longitude;
  int   elevation;          // metres
  // POSIX time zone string, e.g. "PST8PDT,M3.2.0,M11.1.0".
  char  timeZone[48];

  // Daily firmware updates from GitHub.
  bool autoUpdate;

  // LED brightness, percent. tops is the crescent-top LEDs relative to the rest.
  uint8_t brightness;       // 5..100
  uint8_t topsBrightness;   // 0..100

  // LED schedule: when enabled, the lights switch on at scheduleStart and off
  // at scheduleEnd (minutes after midnight, local time). The button still
  // switches them on and off by hand in between.
  bool     scheduleEnabled;
  uint16_t scheduleStart;
  uint16_t scheduleEnd;
};

extern LampSettings settings;

// Load settings from NVS, first saving any new values compiled in from
// secrets.h. Returns false if the WiFi SSID is still missing afterwards.
bool settingsBegin();

// Write every field of `settings` to NVS.
void settingsSave();

#endif // SETTINGS_H
