#include "moon_table.h"

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <LittleFS.h>
#include <WiFiClientSecure.h>
#include <time.h>

#include "github_ca.h"

static const char* TABLE_URL =
    "https://raw.githubusercontent.com/escapedcanadian/moon_lamp/main/moon_table.json";
static const char* CACHE_PATH = "/moon_table.json";

// moon_table.json from the project root, linked into the firmware by
// board_build.embed_txtfiles in platformio.ini (NUL-terminated).
extern const char builtin_table_start[] asm("_binary_moon_table_json_start");

#define MAX_EVENTS  160   // ~5 years of new and full moons
#define MAX_COLOURS 32

struct NamedColour { char name[16]; uint32_t rgb; };

static MoonEvent   events[MAX_EVENTS];
static size_t      eventCount = 0;
static NamedColour colours[MAX_COLOURS];
static size_t      colourCount = 0;
static const char* source = "none";
static bool        fsReady = false;

// Days since 1970-01-01 for a proleptic Gregorian date (Howard Hinnant's
// days_from_civil). Avoids timegm(), which newlib on the ESP32 lacks.
static int64_t daysFromCivil(int y, unsigned m, unsigned d) {
  y -= m <= 2;
  const int64_t era = (y >= 0 ? y : y - 399) / 400;
  const unsigned yoe = (unsigned)(y - era * 400);
  const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + (int64_t)doe - 719468;
}

// "2026-09-26 16:49" (UTC) -> ms since the epoch. Returns false if malformed.
static bool parseUtc(const char* s, uint64_t* out) {
  int y, mo, d, h, mi;
  if (s == nullptr || sscanf(s, "%d-%d-%d %d:%d", &y, &mo, &d, &h, &mi) != 5) return false;
  if (mo < 1 || mo > 12 || d < 1 || d > 31 || h < 0 || h > 23 || mi < 0 || mi > 59) return false;
  const int64_t secs = daysFromCivil(y, mo, d) * 86400LL + h * 3600LL + mi * 60LL;
  *out = (uint64_t)secs * 1000ULL;
  return true;
}

// "#FFA550" -> 0xFFA550.
static bool parseColour(const char* s, uint32_t* out) {
  if (s == nullptr || s[0] != '#' || strlen(s) != 7) return false;
  char* end = nullptr;
  const unsigned long v = strtoul(s + 1, &end, 16);
  if (end == nullptr || *end != '\0') return false;
  *out = (uint32_t)v;
  return true;
}

static void copyStr(char* dest, size_t len, const char* src) {
  strncpy(dest, src ? src : "", len - 1);
  dest[len - 1] = '\0';
}

// Parse a whole table into scratch arrays first and only swap it in if every
// part is valid, so a bad download leaves the working table untouched.
static bool loadFromJson(const char* json, const char* from) {
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, json);
  if (err) {
    Serial.printf("Moon table (%s): JSON error: %s\n", from, err.c_str());
    return false;
  }
  JsonArrayConst evs = doc["events"];
  if (evs.isNull() || evs.size() == 0) {
    Serial.printf("Moon table (%s): no events\n", from);
    return false;
  }

  static MoonEvent newEvents[MAX_EVENTS];
  size_t n = 0;
  for (JsonObjectConst e : evs) {
    if (n >= MAX_EVENTS) {
      Serial.printf("Moon table (%s): more than %d events, rest ignored\n", from, MAX_EVENTS);
      break;
    }
    MoonEvent& ev = newEvents[n];
    const char* phase = e["phase"];
    if (phase == nullptr || (strcmp(phase, "New") != 0 && strcmp(phase, "Full") != 0) ||
        !parseUtc(e["utc"], &ev.utcMillis)) {
      Serial.printf("Moon table (%s): bad event #%u, table rejected\n", from, (unsigned)n + 1);
      return false;
    }
    copyStr(ev.phase, sizeof(ev.phase), phase);
    copyStr(ev.name, sizeof(ev.name), e["name"]);
    copyStr(ev.zodiac, sizeof(ev.zodiac), e["zodiac"]);
    n++;
  }
  // Keep them in time order whatever order the file lists them in.
  for (size_t i = 1; i < n; i++) {
    MoonEvent key = newEvents[i];
    size_t j = i;
    while (j > 0 && newEvents[j - 1].utcMillis > key.utcMillis) {
      newEvents[j] = newEvents[j - 1];
      j--;
    }
    newEvents[j] = key;
  }

  NamedColour newColours[MAX_COLOURS];
  size_t c = 0;
  JsonObjectConst cols = doc["colours"];
  for (JsonPairConst kv : cols) {
    if (c >= MAX_COLOURS) break;
    uint32_t rgb;
    if (!parseColour(kv.value().as<const char*>(), &rgb)) {
      Serial.printf("Moon table (%s): bad colour for %s, ignored\n", from, kv.key().c_str());
      continue;
    }
    copyStr(newColours[c].name, sizeof(newColours[c].name), kv.key().c_str());
    newColours[c].rgb = rgb;
    c++;
  }

  memcpy(events, newEvents, n * sizeof(MoonEvent));
  eventCount = n;
  memcpy(colours, newColours, c * sizeof(NamedColour));
  colourCount = c;
  source = from;
  Serial.printf("Moon table: %u events, %u colours, from %s\n",
                (unsigned)eventCount, (unsigned)colourCount, source);
  return true;
}

void moonTableBegin() {
  // The default partition table names the data partition "spiffs"; LittleFS
  // uses it as-is and formats it on first boot.
  fsReady = LittleFS.begin(true);
  if (!fsReady) Serial.println("Moon table: LittleFS mount failed, cache disabled");

  if (fsReady && LittleFS.exists(CACHE_PATH)) {
    File f = LittleFS.open(CACHE_PATH, "r");
    String cached = f.readString();
    f.close();
    if (loadFromJson(cached.c_str(), "GitHub (cached)")) return;
  }
  loadFromJson(builtin_table_start, "built-in");
}

bool moonTableRefresh() {
  WiFiClientSecure client;
  client.setCACert(GITHUB_ROOT_CA);
  HTTPClient http;
  http.setTimeout(10000);
  if (!http.begin(client, TABLE_URL)) {
    Serial.println("Moon table: could not start download");
    return false;
  }
  const int code = http.GET();
  if (code != HTTP_CODE_OK) {
    Serial.printf("Moon table: download failed (%d), keeping %s\n", code, source);
    http.end();
    return false;
  }
  String body = http.getString();
  http.end();

  if (!loadFromJson(body.c_str(), "GitHub")) {
    Serial.printf("Moon table: downloaded copy rejected, keeping previous\n");
    return false;
  }
  if (fsReady) {
    File f = LittleFS.open(CACHE_PATH, "w");
    if (f) {
      f.print(body);
      f.close();
    }
  }
  return true;
}

const MoonEvent* moonTableNext(uint64_t nowMs) {
  for (size_t i = 0; i < eventCount; i++) {
    if (events[i].utcMillis > nowMs) return &events[i];
  }
  return nullptr;
}

const MoonEvent* moonTableNextFull(uint64_t nowMs) {
  for (size_t i = 0; i < eventCount; i++) {
    if (events[i].utcMillis > nowMs && strcmp(events[i].phase, "Full") == 0) return &events[i];
  }
  return nullptr;
}

const MoonEvent* moonTableNearestFull(uint64_t nowMs) {
  const MoonEvent* best = nullptr;
  uint64_t bestGap = 0;
  for (size_t i = 0; i < eventCount; i++) {
    if (strcmp(events[i].phase, "Full") != 0) continue;
    const uint64_t t = events[i].utcMillis;
    const uint64_t gap = t > nowMs ? t - nowMs : nowMs - t;
    if (best == nullptr || gap < bestGap) {
      best = &events[i];
      bestGap = gap;
    }
  }
  return best;
}

bool moonTableColour(const char* name, uint32_t* rgb) {
  if (name == nullptr) return false;
  for (size_t i = 0; i < colourCount; i++) {
    if (strcmp(colours[i].name, name) == 0) {
      *rgb = colours[i].rgb;
      return true;
    }
  }
  return false;
}

bool moonTableColourForPhase(MoonPhase phase, uint64_t nowMs,
                             uint32_t* rgb, const char** name) {
  const MoonEvent* moon = nullptr;
  switch (phase) {
    case WAXING_CRESCENT:
    case FIRST_QUARTER:
    case WAXING_GIBBOUS:
      moon = moonTableNextFull(nowMs);      // the full moon it is growing toward
      break;
    case FULL_MOON:
      // The API calls it full for a day or so either side of the instant, so
      // take whichever full moon is closest rather than the next one.
      moon = moonTableNearestFull(nowMs);
      break;
    default:
      break;                                // new moon and waning: white
  }
  *name = moon ? moon->name : nullptr;
  return moon != nullptr && moonTableColour(moon->name, rgb);
}

const MoonEvent* moonTableAt(size_t i) {
  return i < eventCount ? &events[i] : nullptr;
}

const char* moonTableSource() { return source; }
size_t moonTableCount() { return eventCount; }

static void localTm(const MoonEvent& e, struct tm* out) {
  const time_t t = (time_t)(e.utcMillis / 1000ULL);
  localtime_r(&t, out);
}

void moonEventLocalDate(const MoonEvent& e, char* buf, size_t len) {
  static const char* MONTHS[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                 "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  struct tm t;
  localTm(e, &t);
  snprintf(buf, len, "%s %d", MONTHS[t.tm_mon], t.tm_mday);
}

void moonEventLocalTime(const MoonEvent& e, char* buf, size_t len) {
  struct tm t;
  localTm(e, &t);
  int h12 = t.tm_hour % 12;
  if (h12 == 0) h12 = 12;
  snprintf(buf, len, "%d:%02d %s", h12, t.tm_min, t.tm_hour < 12 ? "AM" : "PM");
}
