#include "portal.h"

#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <esp_random.h>
#include <vector>

#include "settings.h"
#include "version.h"

static WebServer server(80);
static DNSServer dns;
static std::vector<String> networks;   // nearby SSIDs, for the drop-down
static bool saved = false;
static bool finished = false;
static uint32_t lastActivity = 0;

// Safety net: however long a phone stays joined, give up after this.
static const uint32_t PORTAL_MAX_MS = 15UL * 60UL * 1000UL;

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

static String esc(const String& s) {
  String out;
  out.reserve(s.length() + 8);
  for (char c : s) {
    switch (c) {
      case '&':  out += F("&amp;");  break;
      case '<':  out += F("&lt;");   break;
      case '>':  out += F("&gt;");   break;
      case '"':  out += F("&quot;"); break;
      case '\'': out += F("&#39;");  break;
      default:   out += c;
    }
  }
  return out;
}

static String hhmm(uint16_t minutes) {
  char buf[6];
  snprintf(buf, sizeof(buf), "%02u:%02u", minutes / 60, minutes % 60);
  return buf;
}

// "HH:MM" -> minutes after midnight; false if malformed.
static bool parseHhmm(const String& s, uint16_t& out) {
  int h, m;
  if (sscanf(s.c_str(), "%d:%d", &h, &m) != 2) return false;
  if (h < 0 || h > 23 || m < 0 || m > 59) return false;
  out = (uint16_t)(h * 60 + m);
  return true;
}

static int clampInt(long v, long lo, long hi) {
  return (int)(v < lo ? lo : (v > hi ? hi : v));
}

// Common POSIX time zones, offered as suggestions; any string can be typed.
static const char* const TZ_CHOICES[][2] = {
  {"PST8PDT,M3.2.0,M11.1.0",  "Pacific"},
  {"MST7MDT,M3.2.0,M11.1.0",  "Mountain"},
  {"MST7",                    "Arizona"},
  {"CST6CDT,M3.2.0,M11.1.0",  "Central"},
  {"EST5EDT,M3.2.0,M11.1.0",  "Eastern"},
  {"AST4ADT,M3.2.0,M11.1.0",  "Atlantic"},
  {"NST3:30NDT,M3.2.0,M11.1.0", "Newfoundland"},
  {"AKST9AKDT,M3.2.0,M11.1.0", "Alaska"},
  {"HST10",                   "Hawaii"},
  {"GMT0BST,M3.5.0/1,M10.5.0", "UK"},
  {"CET-1CEST,M3.5.0,M10.5.0/3", "Central Europe"},
};

// ---------------------------------------------------------------------------
// Page
// ---------------------------------------------------------------------------

static const char PAGE_HEAD[] PROGMEM = R"HTML(<!DOCTYPE html>
<html><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Moon Lamp settings</title>
<style>
body{font-family:system-ui,sans-serif;background:#111;color:#eee;margin:0;padding:16px;max-width:520px}
h1{font-size:1.4em;margin:0 0 4px}
h2{font-size:1.05em;margin:22px 0 6px;color:#f3d9a4}
label{display:block;margin:10px 0 3px}
input,select{width:100%;box-sizing:border-box;padding:9px;font-size:1em;border-radius:6px;border:1px solid #555;background:#222;color:#eee}
input[type=checkbox]{width:auto;margin-right:8px}
.row{display:flex;gap:10px}.row>div{flex:1}
.hint{font-size:.85em;color:#aaa;margin-top:3px}
.check{display:flex;align-items:center;margin:12px 0}
.check label{margin:0}
button{width:100%;padding:13px;font-size:1.05em;border:0;border-radius:8px;margin-top:14px}
.save{background:#f3d9a4;color:#111}.close{background:#333;color:#eee}
.foot{font-size:.8em;color:#777;margin-top:20px}
</style></head><body>
<h1>&#127765; Moon Lamp</h1>
)HTML";

static void handleRoot() {
  lastActivity = millis();
  const LampSettings& s = settings;

  String h;
  h.reserve(6000);
  h += FPSTR(PAGE_HEAD);
  h += F("<form method='post' action='/save'>");

  // WiFi
  h += F("<h2>Home WiFi</h2><label for=ssid>Network</label>"
         "<input id=ssid name=ssid list=nets autocomplete=off value=\"");
  h += esc(s.wifiSsid);
  h += F("\"><datalist id=nets>");
  for (const String& n : networks) {
    h += F("<option value=\""); h += esc(n); h += F("\">");
  }
  h += F("</datalist><label for=pass>Password</label>"
         "<input id=pass name=pass type=password autocomplete=off placeholder=\"");
  h += s.wifiPassword[0] ? F("unchanged") : F("none set");
  h += F("\"><div class=hint>Leave blank to keep the current password.</div>");

  // Moon data
  h += F("<h2>Moon data</h2><label for=key>ipgeolocation.io API key</label>"
         "<input id=key name=key autocomplete=off placeholder=\"");
  h += s.ipgeoKey[0] ? F("unchanged") : F("none set");
  h += F("\"><div class=hint>Leave blank to keep the current key.</div>");

  // Location
  h += F("<h2>Location</h2><div class=row><div><label for=lat>Latitude</label>"
         "<input id=lat name=lat inputmode=decimal value=\"");
  h += String(s.latitude, 4);
  h += F("\"></div><div><label for=lon>Longitude</label>"
         "<input id=lon name=lon inputmode=decimal value=\"");
  h += String(s.longitude, 4);
  h += F("\"></div></div><label for=elev>Elevation (metres)</label>"
         "<input id=elev name=elev type=number value=\"");
  h += s.elevation;
  h += F("\"><label for=tz>Time zone</label><select id=tz name=tz>");
  bool tzListed = false;
  for (auto& z : TZ_CHOICES) {
    const bool sel = strcmp(z[0], s.timeZone) == 0;
    tzListed |= sel;
    h += F("<option value=\""); h += esc(z[0]); h += '"';
    if (sel) h += F(" selected");
    h += '>'; h += z[1]; h += F("</option>");
  }
  if (!tzListed) {
    h += F("<option selected value=\""); h += esc(s.timeZone); h += F("\">");
    h += esc(s.timeZone); h += F("</option>");
  }
  h += F("</select>");

  // Display
  h += F("<h2>Display</h2><label for=bg>Background</label><select id=bg name=bg>"
         "<option value=dark");
  if (s.darkBackground) h += F(" selected");
  h += F(">White on black</option><option value=light");
  if (!s.darkBackground) h += F(" selected");
  h += F(">Black on white</option></select>");

  // Lights
  h += F("<h2>Lights</h2><div class=row><div><label for=br>Brightness %</label>"
         "<input id=br name=br type=number min=5 max=100 value=\"");
  h += s.brightness;
  h += F("\"></div><div><label for=tops>Top LEDs %</label>"
         "<input id=tops name=tops type=number min=0 max=100 value=\"");
  h += s.topsBrightness;
  h += F("\"></div></div><div class=hint>Top LEDs are relative to the rest; "
         "35 is the tuned setting.</div>"
         "<div class=check><input type=checkbox id=sched name=sched");
  if (s.scheduleEnabled) h += F(" checked");
  h += F("><label for=sched>Switch the lights on and off by time</label></div>"
         "<div class=row><div><label for=on>On at</label>"
         "<input id=on name=on type=time value=\"");
  h += hhmm(s.scheduleStart);
  h += F("\"></div><div><label for=off>Off at</label>"
         "<input id=off name=off type=time value=\"");
  h += hhmm(s.scheduleEnd);
  h += F("\"></div></div><div class=hint>The button still turns them on and "
         "off by hand in between.</div>");

  // Updates
  h += F("<h2>Updates</h2><div class=check><input type=checkbox id=upd name=upd");
  if (s.autoUpdate) h += F(" checked");
  h += F("><label for=upd>Install new firmware from GitHub automatically</label></div>");

  h += F("<button class=save type=submit>Save and start the lamp</button></form>"
         "<form method='post' action='/close'>"
         "<button class=close type=submit>Close without saving</button></form>"
         "<div class=foot>Firmware " FW_VERSION "</div></body></html>");

  server.send(200, "text/html", h);
}

static void sendMessage(const char* title, const String& body) {
  String h;
  h += FPSTR(PAGE_HEAD);
  h += F("<h2>"); h += title; h += F("</h2><p>"); h += body;
  h += F("</p><p>You can leave this network now.</p></body></html>");
  server.send(200, "text/html", h);
}

static void handleSave() {
  lastActivity = millis();
  LampSettings s = settings;   // edit a copy; commit only if all is well
  String err;

  String ssid = server.arg("ssid");
  ssid.trim();
  if (ssid.length() == 0 || ssid.length() >= sizeof(s.wifiSsid)) {
    err += F("WiFi network name must be 1-32 characters.<br>");
  } else {
    strlcpy(s.wifiSsid, ssid.c_str(), sizeof(s.wifiSsid));
  }

  String pass = server.arg("pass");
  if (pass.length() > 0) {
    if (pass.length() >= sizeof(s.wifiPassword)) {
      err += F("WiFi password is too long.<br>");
    } else {
      strlcpy(s.wifiPassword, pass.c_str(), sizeof(s.wifiPassword));
    }
  }

  String key = server.arg("key");
  key.trim();
  if (key.length() > 0) {
    if (key.length() >= sizeof(s.ipgeoKey)) {
      err += F("API key is too long.<br>");
    } else {
      strlcpy(s.ipgeoKey, key.c_str(), sizeof(s.ipgeoKey));
    }
  }

  const float lat = server.arg("lat").toFloat();
  const float lon = server.arg("lon").toFloat();
  if (lat < -90 || lat > 90 || server.arg("lat").length() == 0) {
    err += F("Latitude must be between -90 and 90.<br>");
  } else {
    s.latitude = lat;
  }
  if (lon < -180 || lon > 180 || server.arg("lon").length() == 0) {
    err += F("Longitude must be between -180 and 180.<br>");
  } else {
    s.longitude = lon;
  }
  s.elevation = clampInt(server.arg("elev").toInt(), -500, 9000);

  String tz = server.arg("tz");
  if (tz.length() > 0 && tz.length() < sizeof(s.timeZone)) {
    strlcpy(s.timeZone, tz.c_str(), sizeof(s.timeZone));
  }

  s.darkBackground = server.arg("bg") != "light";
  s.brightness     = (uint8_t)clampInt(server.arg("br").toInt(), 5, 100);
  s.topsBrightness = (uint8_t)clampInt(server.arg("tops").toInt(), 0, 100);
  s.autoUpdate     = server.hasArg("upd");

  s.scheduleEnabled = server.hasArg("sched");
  if (!parseHhmm(server.arg("on"), s.scheduleStart) ||
      !parseHhmm(server.arg("off"), s.scheduleEnd)) {
    if (s.scheduleEnabled) err += F("Enter both schedule times.<br>");
  } else if (s.scheduleEnabled && s.scheduleStart == s.scheduleEnd) {
    err += F("The on and off times must be different.<br>");
  }

  if (err.length()) {
    sendMessage("Not saved", err + F("<br><a href='/' style='color:#f3d9a4'>Back</a>"));
    return;
  }

  settings = s;
  settingsSave();
  saved = true;
  finished = true;
  sendMessage("Saved", String(F("The lamp will now join ")) + esc(s.wifiSsid) + '.');
}

static void handleClose() {
  finished = true;
  sendMessage("Closed", F("Nothing was changed. The lamp is starting."));
}

// Anything else - including the phone's "is there internet?" probes - goes to
// the settings page, which is what makes the phone open it by itself.
static void handleOther() {
  lastActivity = millis();
  server.sendHeader("Location", "http://192.168.4.1/", true);
  server.send(302, "text/plain", "");
}

// ---------------------------------------------------------------------------
// Public
// ---------------------------------------------------------------------------

void portalStart(PortalInfo& info) {
  saved = false;
  finished = false;

  // Random 8-character password; no 0/o/1/l/i, so it reads unambiguously.
  static const char ALPHABET[] = "abcdefghjkmnpqrstuvwxyz23456789";
  for (int i = 0; i < 8; ++i) {
    info.password[i] = ALPHABET[esp_random() % (sizeof(ALPHABET) - 1)];
  }
  info.password[8] = '\0';

  // Scan first, for the network drop-down.
  WiFi.mode(WIFI_AP_STA);

  // Name from the end of the MAC (readable once WiFi is running), so two lamps
  // would not clash.
  uint8_t mac[6];
  WiFi.macAddress(mac);
  snprintf(info.ssid, sizeof(info.ssid), "MoonLamp-%02X%02X", mac[4], mac[5]);
  networks.clear();
  const int n = WiFi.scanNetworks();
  for (int i = 0; i < n && networks.size() < 20; ++i) {
    String name = WiFi.SSID(i);
    if (name.length() == 0) continue;
    bool dup = false;
    for (const String& seen : networks) dup |= (seen == name);
    if (!dup) networks.push_back(name);
  }
  WiFi.scanDelete();
  Serial.printf("Portal: %d networks nearby\n", (int)networks.size());

  WiFi.softAP(info.ssid, info.password);
  dns.setErrorReplyCode(DNSReplyCode::NoError);
  dns.start(53, "*", WiFi.softAPIP());

  static bool routesAdded = false;   // the portal can open more than once
  if (!routesAdded) {
    server.on("/", HTTP_GET, handleRoot);
    server.on("/save", HTTP_POST, handleSave);
    server.on("/close", HTTP_POST, handleClose);
    server.onNotFound(handleOther);
    routesAdded = true;
  }
  server.begin();

  Serial.printf("Portal: network %s, page http://%s/\n", info.ssid,
                WiFi.softAPIP().toString().c_str());
}

bool portalRun(uint32_t idleMs, void (*service)(uint32_t)) {
  const uint32_t start = millis();
  lastActivity = start;
  while (!finished) {
    dns.processNextRequest();
    server.handleClient();
    if (WiFi.softAPgetStationNum() > 0) lastActivity = millis();
    if (millis() - lastActivity > idleMs) {
      Serial.println("Portal: nobody connected, carrying on");
      break;
    }
    if (millis() - start > PORTAL_MAX_MS) {
      Serial.println("Portal: open too long, carrying on");
      break;
    }
    service(10);
  }
  // Let the phone receive the "Saved" page before the network goes away.
  if (finished) {
    for (int i = 0; i < 100; ++i) { server.handleClient(); service(10); }
  }
  return saved;
}

void portalStop() {
  server.stop();
  dns.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  Serial.println("Portal: closed");
}
