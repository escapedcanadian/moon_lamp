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

// Defaults for anything never stored.
static const float    DEFAULT_LAT        = 33.143f;
static const float    DEFAULT_LON        = -117.166f;
static const int      DEFAULT_ELEV       = 900;
static const char*    DEFAULT_TZ         = "PST8PDT,M3.2.0,M11.1.0";
static const uint8_t  DEFAULT_BRIGHTNESS = 100;
static const uint8_t  DEFAULT_TOPS       = 35;
static const uint16_t DEFAULT_SCHED_ON   = 18 * 60;   // 6:00 pm
static const uint16_t DEFAULT_SCHED_OFF  = 23 * 60;   // 11:00 pm

#if HAVE_SECRETS
// FNV-1a, to recognise a secrets.h that has already been copied in.
static uint32_t fnv1a(uint32_t h, const char* s) {
  for (; *s; ++s) { h ^= (uint8_t)*s; h *= 16777619u; }
  return h ^ 0xFF;   // field separator
}

// Copy secrets.h into NVS - but only when its contents differ from the last
// copy made. Copying on every boot would undo changes made on the settings
// page each time the lamp restarted.
static void seedFromSecrets(Preferences& p) {
  uint32_t h = 2166136261u;
  h = fnv1a(h, SECRET_WIFI_SSID);
  h = fnv1a(h, SECRET_WIFI_PASSWORD);
  h = fnv1a(h, SECRET_IPGEO_KEY);
#ifdef SECRET_DARK_BACKGROUND
  h = fnv1a(h, SECRET_DARK_BACKGROUND ? "1" : "0");
#endif
  if (p.getUInt("seed", 0) == h) return;

  if (SECRET_WIFI_SSID[0])     p.putString("ssid", SECRET_WIFI_SSID);
  if (SECRET_WIFI_PASSWORD[0]) p.putString("pass", SECRET_WIFI_PASSWORD);
  if (SECRET_IPGEO_KEY[0])     p.putString("ipgeo", SECRET_IPGEO_KEY);
#ifdef SECRET_DARK_BACKGROUND
  p.putBool("dark", SECRET_DARK_BACKGROUND != 0);
#endif
  p.putUInt("seed", h);
  Serial.println("Settings: copied secrets.h into settings memory");
}
#endif

bool settingsBegin() {
  Preferences p;
  p.begin(NVS_NAMESPACE, false);

#if HAVE_SECRETS
  seedFromSecrets(p);
#endif

  p.getString("ssid", settings.wifiSsid, sizeof(settings.wifiSsid));
  p.getString("pass", settings.wifiPassword, sizeof(settings.wifiPassword));
  p.getString("ipgeo", settings.ipgeoKey, sizeof(settings.ipgeoKey));
  settings.darkBackground  = p.getBool("dark", true);
  settings.latitude        = p.getFloat("lat", DEFAULT_LAT);
  settings.longitude       = p.getFloat("lon", DEFAULT_LON);
  settings.elevation       = p.getInt("elev", DEFAULT_ELEV);
  if (p.getString("tz", settings.timeZone, sizeof(settings.timeZone)) == 0) {
    strlcpy(settings.timeZone, DEFAULT_TZ, sizeof(settings.timeZone));
  }
  settings.autoUpdate      = p.getBool("autoupd", true);
  settings.brightness      = p.getUChar("bright", DEFAULT_BRIGHTNESS);
  settings.topsBrightness  = p.getUChar("tops", DEFAULT_TOPS);
  settings.scheduleEnabled = p.getBool("sched", false);
  settings.scheduleStart   = p.getUShort("schOn", DEFAULT_SCHED_ON);
  settings.scheduleEnd     = p.getUShort("schOff", DEFAULT_SCHED_OFF);
  p.end();

  Serial.printf("Settings: WiFi \"%s\", API key %s, %s background\n",
                settings.wifiSsid, settings.ipgeoKey[0] ? "present" : "MISSING",
                settings.darkBackground ? "dark" : "light");
  Serial.printf("Settings: location %.3f, %.3f, %d m, TZ %s\n",
                settings.latitude, settings.longitude, settings.elevation,
                settings.timeZone);
  Serial.printf("Settings: brightness %u%%, tops %u%%, updates %s, schedule ",
                settings.brightness, settings.topsBrightness,
                settings.autoUpdate ? "on" : "off");
  if (settings.scheduleEnabled) {
    Serial.printf("%02u:%02u-%02u:%02u\n",
                  settings.scheduleStart / 60, settings.scheduleStart % 60,
                  settings.scheduleEnd / 60, settings.scheduleEnd % 60);
  } else {
    Serial.println("off");
  }

  if (settings.wifiSsid[0] == '\0') {
    Serial.println("Settings: no WiFi network stored. Use the settings page at "
                   "start-up, or secrets.h over USB.");
    return false;
  }
  return true;
}

void settingsSave() {
  Preferences p;
  p.begin(NVS_NAMESPACE, false);
  p.putString("ssid", settings.wifiSsid);
  p.putString("pass", settings.wifiPassword);
  p.putString("ipgeo", settings.ipgeoKey);
  p.putBool("dark", settings.darkBackground);
  p.putFloat("lat", settings.latitude);
  p.putFloat("lon", settings.longitude);
  p.putInt("elev", settings.elevation);
  p.putString("tz", settings.timeZone);
  p.putBool("autoupd", settings.autoUpdate);
  p.putUChar("bright", settings.brightness);
  p.putUChar("tops", settings.topsBrightness);
  p.putBool("sched", settings.scheduleEnabled);
  p.putUShort("schOn", settings.scheduleStart);
  p.putUShort("schOff", settings.scheduleEnd);
  p.end();
  Serial.println("Settings: saved from the settings page");
}
