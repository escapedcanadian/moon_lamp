#include "settings.h"

#include <Preferences.h>

#if __has_include("secrets.h")
#include "secrets.h"
#define HAVE_SECRETS 1
#else
#define HAVE_SECRETS 0
#endif

LampSettings settings = {};

static const char* NVS_NAMESPACE = "lamp";

// Write key only when the stored value differs, to spare flash wear.
static void storeIfChanged(Preferences& p, const char* key, const char* value) {
  if (value == nullptr || value[0] == '\0') return;
  if (p.getString(key, "") != value) {
    p.putString(key, value);
    Serial.printf("Settings: saved %s from secrets.h\n", key);
  }
}

static void storeBoolIfChanged(Preferences& p, const char* key, bool value) {
  if (!p.isKey(key) || p.getBool(key) != value) {
    p.putBool(key, value);
    Serial.printf("Settings: saved %s from secrets.h\n", key);
  }
}

bool settingsBegin() {
  Preferences p;
  p.begin(NVS_NAMESPACE, false);

#if HAVE_SECRETS
  storeIfChanged(p, "ssid", SECRET_WIFI_SSID);
  storeIfChanged(p, "pass", SECRET_WIFI_PASSWORD);
  storeIfChanged(p, "ipgeo", SECRET_IPGEO_KEY);
#ifdef SECRET_DARK_BACKGROUND
  storeBoolIfChanged(p, "dark", SECRET_DARK_BACKGROUND != 0);
#endif
#endif

  p.getString("ssid", settings.wifiSsid, sizeof(settings.wifiSsid));
  p.getString("pass", settings.wifiPassword, sizeof(settings.wifiPassword));
  p.getString("ipgeo", settings.ipgeoKey, sizeof(settings.ipgeoKey));
  settings.darkBackground = p.getBool("dark", true);
  p.end();

  Serial.printf("Settings: WiFi \"%s\", API key %s, %s background\n",
                settings.wifiSsid, settings.ipgeoKey[0] ? "present" : "MISSING",
                settings.darkBackground ? "dark" : "light");
  if (settings.wifiSsid[0] == '\0') {
    Serial.println("Settings: no WiFi credentials stored. Create secrets.h and "
                   "flash once over USB.");
    return false;
  }
  return true;
}
