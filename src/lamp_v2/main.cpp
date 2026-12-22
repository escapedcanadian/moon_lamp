#include <Arduino.h>
// #include <SPI.h>
#include <GxEPD2_BW.h>
#include <GxEPD2_4C.h>
#include <Fonts/FreeMonoBold9pt7b.h>
#include <Fonts/FreeSerif12pt7b.h>
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "esp_timer.h"
#include <esp_sleep.h>
#include "HTTPClient.h"
#include <WiFi.h>
#include <ArduinoJson.h>
#include "moon_bitmaps.h"
#include "moon_table.h"
#include "moon_phase.h"
#include "moon_leds.h"
#include "settings.h"
#include "ota.h"
#include "version.h"
#include "portal.h"

// Display style comes from settings.darkBackground (stored in NVS, see
// settings.h). INK is text and the lit moon; PAPER is the background.
#define INK   (settings.darkBackground ? GxEPD_WHITE : GxEPD_BLACK)
#define PAPER (settings.darkBackground ? GxEPD_BLACK : GxEPD_WHITE)

// Border waveform (SSD1680 command 0x3C) for the thin strip round the active
// pixels, which the image cannot reach. 0x50 drives it black (chosen on the
// lamp with the epaper_black test); 0x05, the driver's own value, drives it
// white. It follows the background.
#define EPD_BORDER (settings.darkBackground ? 0x50 : 0x05)

// GDEY0213B74 driver that keeps our border setting. The driver writes 0x05 to
// 0x3C every time it re-initialises the panel (after each hibernate), so the
// border is set again just before every refresh. By then the image has been
// written, which is when any re-init happens.
class LampPanel : public GxEPD2_213_GDEY0213B74 {
 public:
  using GxEPD2_213_GDEY0213B74::GxEPD2_213_GDEY0213B74;
  void refresh(bool partial_update_mode = false) {
    setBorder();
    GxEPD2_213_GDEY0213B74::refresh(partial_update_mode);
  }
  void refresh(int16_t x, int16_t y, int16_t w, int16_t h) {
    setBorder();
    GxEPD2_213_GDEY0213B74::refresh(x, y, w, h);
  }
 private:
  void setBorder() {
    _writeCommand(0x3C);
    _writeData(EPD_BORDER);
  }
};

// Display object for Seeed XIAO + GDEY0213B74
GxEPD2_BW<LampPanel, LampPanel::HEIGHT> display(LampPanel(D1,D3,D0,D5));

// WiFi credentials and the API key are not in the source any more: they are
// held in NVS and loaded by settingsBegin() - see settings.h.

// Location and time zone come from settings (see settings.h).

// Screen offsets

static const GFXfont* primaryFont = &FreeMonoBold9pt7b;
static const GFXfont* largeFont = &FreeSerif12pt7b;
static const uint16_t primaryFontBaseline = 17;
static const uint16_t largeFontBaseline = 21;
// NOMINAL height of the clock bar. The band actually refreshed is taller:
// setPartialWindow() rotates first, then rounds x and w to multiples of 8, so
// (0,0,250,20) becomes native x=96 w=32 and wipes rotated rows 0..25.
// Nothing whose pixels must survive may sit above row 26.
// This cannot simply be reduced - the next alignment step down covers only rows
// 0..17, and the '/' in the date descends to row 19, so it would be clipped.
static const uint16_t TIME_BAR_HEIGHT = 20;
static const uint16_t SCREEN_WIDTH = 250;
static const uint16_t SCREEN_HEIGHT = 122;
static const uint16_t PRIMARY_FONT_HEIGHT = 13;

// Position points
// Raises the moon disc and the rise/set blocks positioned relative to it.
// Was 6; raised to 8 to put 2px between the bottom of the disc (row 79) and the
// capitals of the event name line (row 81).
//
// The large phase text deliberately does NOT move with it. It is centred, while
// the "Moon" and "Sun" labels are at x=0 and x=218, so the phase descenders and
// those labels can share row 46 without ever touching.
static const uint16_t MOON_LIFT = 8;
static const uint16_t MOON_CENTER_X = SCREEN_WIDTH /2;
static const uint16_t MOON_CENTER_Y = (SCREEN_HEIGHT - TIME_BAR_HEIGHT) /2 + TIME_BAR_HEIGHT - MOON_LIFT ;
static const uint16_t MOON_RADIUS = 16;
// Vertical offset of the whole moon/sun rise-and-set block - the "Moon"/"Sun"
// labels, the up/down arrow bitmaps and the time text - relative to
// MOON_CENTER_Y. The moon disc itself is not affected, so this moves that block
// independently of the moon.
// Was 6; reduced to 5 to lift the block by 1px.
static const uint16_t EVENT_DROP = 5;
// Extra lift for the MOON side of that block only ("Moon", its arrows and
// times), so the moonset time clears the event name line below it. The Sun
// side stays at EVENT_DROP.
static const uint16_t MOON_EVENT_LIFT = 2;


// MoonPhase now lives in moon_phase.h, shared with moon_leds.*

// Moonstruck API (the key comes from settings.ipgeoKey)
const char* MS_BASE_URL = "https://api.ipgeolocation.io/v2/astronomy";
// MoonStruck MS;

// Structure for recording Astronomical data.
//
// These are fixed char buffers rather than const char*. They used to point
// straight into the JsonDocument inside fetchMoonstruckData(), which is a local
// and is destroyed when that function returns - so every one of them dangled,
// and the display showed whatever the heap happened to be reused for.
#define MS_CLOCK_LEN  8   // "07:17", or "-:-" when there is no event
#define MS_STATUS_LEN 32  // "Always below the horizon"

struct Moonstruck {
  char sunrise[MS_CLOCK_LEN]; // "07:17"
  char sunset[MS_CLOCK_LEN]; // "16:39"
  char moonrise[MS_CLOCK_LEN]; // "15:29"
  char moonset[MS_CLOCK_LEN]; // "05:56"
  char moon_status[MS_STATUS_LEN]; // "-"
  MoonPhase moon_phase; // "Waxing Gibbous"
  bool  fresh; // Was successully updated on the last request
};

// Astronomical data - initialized for testing but will be overwritten by API call
Moonstruck MS = {"07:17", "16:39", "-:-", "-:-", "Always below the horizon", WAXING_GIBBOUS, false};

// Copy a JSON string field into a fixed buffer, always NUL-terminated.
// A missing or non-string field becomes "-:-" so the display logic, which
// compares against that sentinel, keeps working instead of seeing a null.
static void msCopyField(char* dest, size_t destLen, JsonVariantConst value,
                        const char* fallback = "-:-") {
  const char* src = value.as<const char*>();
  if (src == nullptr) src = fallback;
  strncpy(dest, src, destLen - 1);
  dest[destLen - 1] = '\0';
}

// The four chamber GPIOs (D9/D7/D4/D6) are gone. The ring is now 16 WS2812B on
// a single data line, D4, via a 74AHCT125 level shifter - see moon_leds.cpp.
// D9, D7 and D6 are free.

// GPIO Pin for the button
constexpr  uint8_t BUTTON_GPIO = D2;
volatile bool lamp_on = false;
// Press accounting, reported from loop(). The poll callback must not call
// Serial - these are just counters it bumps, so bounce that was filtered out
// is still visible in the log.
static volatile uint32_t buttonPressCount = 0;   // debounced presses accepted
static volatile uint32_t buttonRawChanges = 0;   // raw pin changes, bounce included

// NTP / time settings
static const  char* ntpServer = "pool.ntp.org";

enum RelativeDay {
  DAY_OTHER,
  DAY_TODAY,
  DAY_TOMORROW
};

// Daily refresh bookkeeping (day of year, local time). Each is set only when
// that part of the refresh SUCCEEDS, so a failure is retried - every
// DAILY_RETRY_MS - instead of waiting a whole day for the next rollover.
static int moonDataDay = -1;   // last successful moon data fetch
static int githubDay   = -1;   // last moon table refresh + update check
static int lastAttemptDay = -1;         // day of the last attempt
static bool noDataShown = false;        // "No Data" is on screen now
static uint32_t lastDailyAttempt = 0;   // millis() of the last attempt
static const uint32_t DAILY_RETRY_MS = 10UL * 60UL * 1000UL;


// Event IDs for different timers
enum EventType {
    FIRST_MINUTE_TICK,
    MINUTE_TICK,
    MIDNIGHT_UPDATE,
    BUTTON_PRESS
};

// Queue handle. Created at the very top of setup(), before the button is
// attached, so presses are queued from power-on rather than dropped until the
// network is up.
QueueHandle_t timerQueue = NULL;

// False until the first successful moon fetch. Until then MS.moon_phase is its
// zero value (new moon), so switching the lamp on leaves the ring dark.
static bool moonDataReady = false;

// Timer handles
esp_timer_handle_t minute_timer = nullptr;
// esp_timer_handle_t midnight_timer = nullptr;

static bool first_minute = true;
// Timer callbacks
void minuteCb(void* arg) {
    if (first_minute) {
        first_minute = false;
        // Start periodic timer now that we’re aligned
        esp_timer_start_periodic(minute_timer, 60ULL * 1000000ULL);
    }
    EventType evt = MINUTE_TICK;
    BaseType_t xHigherPriorityTaskWoken = pdFALSE;
    xQueueSendFromISR(timerQueue, &evt, &xHigherPriorityTaskWoken);
    if (xHigherPriorityTaskWoken) portYIELD_FROM_ISR();
}

/* void midnightCb(void* arg) {
    EventType evt = MIDNIGHT_UPDATE;
    BaseType_t xHigherPriorityTaskWoken = pdFALSE;
    xQueueSendFromISR(timerQueue, &evt, &xHigherPriorityTaskWoken);
    if (xHigherPriorityTaskWoken) portYIELD_FROM_ISR();
}
 */

// Moon Phase translating functions


const char* phaseToString(MoonPhase p) {
  switch (p) {
    case NEW_MOON:         return "New Moon"; 
    case WAXING_CRESCENT:  return "Waxing Crescent";
    case FIRST_QUARTER:    return "First Quarter";
    case WAXING_GIBBOUS:   return "Waxing Gibbous";
    case FULL_MOON:        return "Full Moon";
    case WANING_GIBBOUS:   return "Waning Gibbous";
    case LAST_QUARTER:     return "Last Quarter";
    case WANING_CRESCENT:  return "Waning Crescent";
    default:              return "Data Unavailable";
  }
}

MoonPhase stringToPhase(const char* s) {
  if (!s) return MoonPhase::UNRECOGNIZED;   // missing field, not a crash
  if (!strcmp(s, "NEW_MOON"))   return MoonPhase::NEW_MOON;
  if (!strcmp(s, "WAXING_CRESCENT"))   return MoonPhase::WAXING_CRESCENT;
  if (!strcmp(s, "FIRST_QUARTER")) return MoonPhase::FIRST_QUARTER;
  if (!strcmp(s, "WAXING_GIBBOUS")) return MoonPhase::WAXING_GIBBOUS;
  if (!strcmp(s, "FULL_MOON"))  return MoonPhase::FULL_MOON;
  if (!strcmp(s, "WANING_GIBBOUS")) return MoonPhase::WANING_GIBBOUS;
  if (!strcmp(s, "LAST_QUARTER"))  return MoonPhase::LAST_QUARTER;
  if (!strcmp(s, "WANING_CRESCENT"))   return MoonPhase::WANING_CRESCENT;
  return MoonPhase::UNRECOGNIZED ; // default or error handling
}

// Forward declarations
void showError(const String& msg);
bool initializeAll();
bool initWiFi();
bool updateNTPTime();
bool initDisplay();
bool initAPIService();
bool initTimers();
bool initGPIOPins();
void updateTimeDisplay();
void updateDataDisplay();
void displayMoonPhase();
bool fetchMoonstruckData(Moonstruck& ms);
RelativeDay getRelativeDay(uint64_t eventUtcMillis);
void buttonPollCb(void* arg);
void setChamberLamps();
bool currentMoonColour(uint32_t* rgb, const char** name);
void refreshFromGitHub();
void handleEvent(EventType evt);
void waitServicingEvents(uint32_t ms);
bool ensureWiFi();
void dailyRefresh(int today);
void applyLightSettings();
void runSettingsPortal();
bool scheduleWantsOn();

// Last on/off state the schedule asked for. The schedule acts only when this
// changes, so the button can still override it in between.
static bool scheduleState = false;

void setup() {
  Serial.begin(115200);
  // while (!Serial) delay(10);  // Only use this when connecting with a computer USB port
  delay(100);                    // just enough for Serial to come up

  // SPI.begin(8, -1, 10, 1);

  Serial.println();
  Serial.println("Moon Phase Lamp v" FW_VERSION);

  // Credentials from NVS (seeded from secrets.h on a USB-flashed build), and
  // the moon table from flash or the built-in copy. Neither needs the network.
  settingsBegin();
  moonTableBegin();

  // The event queue has to exist before the button interrupt is attached, or
  // the ISR has nowhere to post and every press during start-up is lost.
  timerQueue = xQueueCreate(10, sizeof(EventType));
  if (timerQueue == NULL) {
      Serial.println("Event queue creation failed");
  }

  // Local hardware FIRST, before anything that can fail or block.
  //
  // The button and the LED ring do not need the network, and they must not be
  // hostage to it: while this sat at the end of initializeAll(), a WiFi failure
  // sent setup() into a 60s retry loop that never reached it. The strip was
  // therefore never blanked - WS2812Bs can power up fully lit - and the button
  // was never attached, so the lamp came up bright white and unresponsive.
  //
  // Blanking the ring this early also keeps it dark through the monitor delay
  // and the whole network bring-up, instead of showing whatever the LEDs
  // happened to latch at power-on.
  initGPIOPins();
  applyLightSettings();

  // Every wait from here to the end of setup() services the button, so the
  // lamp switches on and off even while WiFi is down or retrying.

  // Settings page: open until nobody has been connected for 60 s, or until
  // the settings are saved. (This also gives time to attach a serial monitor.)
  runSettingsPortal();

  Serial.println("Begining initialization ....");

  setenv("TZ", settings.timeZone, 1);
  tzset();

  // If the lamp cannot get going - usually the WiFi network or password is
  // wrong - offer the settings page again rather than just waiting.
  while (!initializeAll()) {
      Serial.println("Setup incomplete: settings page again, then retry");
      runSettingsPortal();
  }

  // Latest moon table, then any firmware update (which restarts the lamp if it
  // installs one). Both repeat daily at the date rollover.
  refreshFromGitHub();

  // Make the initial display update
  updateDataDisplay();
  updateTimeDisplay();
  display.hibernate();

  // initializeAll() has just tried today's fetch and refreshFromGitHub() the
  // table. Record what succeeded; anything that failed is retried by the
  // minute tick.
  {
    time_t now = time(nullptr);
    struct tm tm_now;
    localtime_r(&now, &tm_now);
    githubDay = tm_now.tm_yday;
    if (MS.fresh) moonDataDay = tm_now.tm_yday;
    else noDataShown = true;   // the start-up screen already says so
    lastAttemptDay = tm_now.tm_yday;
    lastDailyAttempt = millis();
  }

  // Hand the ring the phase we just fetched. If the button was pressed during
  // start-up the lamp is already on, and this is when the phase appears.
  moonDataReady = true;
  if (settings.scheduleEnabled) {
    scheduleState = scheduleWantsOn();
    lamp_on = scheduleState;
    Serial.printf("Schedule: lights %s now\n", lamp_on ? "on" : "off");
  }
  setChamberLamps();

  Serial.println("Initialization complete.");
}

// Brightness settings -> LED driver. Bank 4 and 5 are the crescent tops.
void applyLightSettings() {
  moonLedsSetMaster(settings.brightness / 100.0f);
  moonLedsSetBankTrim(4, settings.topsBrightness / 100.0f);
  moonLedsSetBankTrim(5, settings.topsBrightness / 100.0f);
}

// True if the current local time is inside the schedule's on period. The
// period may run past midnight (e.g. on 18:00, off 01:00).
bool scheduleWantsOn() {
  time_t now = time(nullptr);
  struct tm t;
  localtime_r(&now, &t);
  const uint16_t m = t.tm_hour * 60 + t.tm_min;
  const uint16_t on = settings.scheduleStart, off = settings.scheduleEnd;
  return on < off ? (m >= on && m < off) : (m >= on || m < off);
}

// Show the settings network on the display and serve the settings page.
void runSettingsPortal() {
  initDisplay();
  PortalInfo info;
  portalStart(info);

  char line[40];
  display.setFullWindow();
  display.firstPage();
  do {
    display.fillScreen(PAPER);
    display.setTextColor(INK);
    display.setFont(primaryFont);
    int16_t y = primaryFontBaseline;
    display.setCursor(0, y);           display.print("Lamp settings:");
    y += 19;
    snprintf(line, sizeof(line), "WiFi %s", info.ssid);
    display.setCursor(0, y);           display.print(line);
    y += 17;
    snprintf(line, sizeof(line), "Password %s", info.password);
    display.setCursor(0, y);           display.print(line);
    y += 17;
    display.setCursor(0, y);           display.print("Then open");
    y += 17;
    display.setCursor(0, y);           display.print("http://192.168.4.1");
    y += 19;
    display.setCursor(0, y);           display.print("Unused: starts in 60s");
  } while (display.nextPage());

  const bool saved = portalRun(60UL * 1000UL, waitServicingEvents);
  portalStop();

  if (saved) {
    applyLightSettings();
    setenv("TZ", settings.timeZone, 1);
    tzset();
    if (moonDataReady) setChamberLamps();
  }
}

void loop()
{
  //Serial.println("loop");
  // delay(1000);

  EventType evt;
  if (xQueueReceive(timerQueue, &evt, portMAX_DELAY) == pdTRUE) {
    handleEvent(evt);
  }
}

// True while handleEvent() is running. The daily refresh it performs calls
// updateNTPTime(), which waits through waitServicingEvents(); servicing the
// queue there would run a second event inside the first.
static bool inEventHandler = false;

// Wait for ms milliseconds, acting on any queued events (in practice, button
// presses) as they arrive instead of letting them pile up behind a delay().
// Inside an event handler it is a plain delay; presses stay queued and are
// handled as soon as the current event finishes.
void waitServicingEvents(uint32_t ms) {
  if (timerQueue == NULL || inEventHandler) {
    delay(ms);
    return;
  }
  const uint32_t start = millis();
  for (;;) {
    const uint32_t elapsed = millis() - start;
    if (elapsed >= ms) return;
    EventType evt;
    if (xQueueReceive(timerQueue, &evt, pdMS_TO_TICKS(ms - elapsed)) == pdTRUE) {
      handleEvent(evt);
    }
  }
}

void handleEvent(EventType evt) {
    inEventHandler = true;
    switch (evt) {
        // Braces matter here: these declarations are scoped to the case, which
        // is what lets a second case label follow without the compiler
        // complaining that a jump crosses an initialization.
        case MINUTE_TICK: {
            Serial.println("Minute tick: update time display");

            time_t now = time(nullptr);
            struct tm tm_now;
            localtime_r(&now, &tm_now);

            // New day, or an earlier attempt today failed: refresh, but no
            // more often than every DAILY_RETRY_MS while it keeps failing.
            const bool due = tm_now.tm_yday != moonDataDay ||
                             tm_now.tm_yday != githubDay;
            if (due && (tm_now.tm_yday != lastAttemptDay ||
                        millis() - lastDailyAttempt >= DAILY_RETRY_MS)) {
                dailyRefresh(tm_now.tm_yday);
            }

            // LED schedule: act when the wanted state changes, so a press of
            // the button in between is left alone until the next on/off time.
            if (settings.scheduleEnabled) {
                const bool want = scheduleWantsOn();
                if (want != scheduleState) {
                    scheduleState = want;
                    lamp_on = want;
                    Serial.printf("Schedule: lights %s\n", want ? "on" : "off");
                    setChamberLamps();
                }
            }
            updateTimeDisplay();
            break;
        }
        case BUTTON_PRESS: {
            lamp_on = !lamp_on;
            Serial.printf("Button pressed: press #%u (%u raw pin changes so far)\n",
                          (unsigned)buttonPressCount,
                          (unsigned)buttonRawChanges);
            Serial.printf("  lamp now %s\n", lamp_on ? "ON" : "off");
            if (lamp_on && !moonDataReady) {
                Serial.println("  no moon data yet: the ring stays dark until the first fetch");
            }
            setChamberLamps();
            // One-second green flash so every press is visibly acknowledged,
            // including at a new moon, when "on" otherwise shows nothing.
            moonLedsFlash(1000);
            break;
        }
/*         case MIDNIGHT_UPDATE:
            Serial.println("Midnight: fetch new astronomical data");
            updateNTPTime();
            fetchMoonstruckData(MS);
            updateDataDisplay();
            time_t now = time(nullptr);
            struct tm tm_now;
            localtime_r(&now, &tm_now);
            tm_now.tm_hour = 0;
            tm_now.tm_min = 0;
            tm_now.tm_sec = 0;
            time_t next_midnight = mktime(&tm_now) + 24*3600;
            int64_t delay_us = (next_midnight - now) * 1000000LL;
            esp_timer_start_once(midnight_timer, delay_us);
            break; */
    }
    inEventHandler = false;
}

bool initializeAll() {
    // Try each resource.
    // initDisplay() must come first: initWiFi() reports its progress with
    // display.println()/display.display(), and used to do so before the panel
    // had been initialised at all.
    if (!initDisplay()) return false;
    if (!initWiFi()) return false;
    if (!updateNTPTime()) return false;
    if (!initAPIService()) return false;
    if (!initTimers()) return false;
    // initGPIOPins() is deliberately NOT here - see setup(). It used to be, and
    // because it runs the LED ring and the button, a WiFi failure meant the
    // strip was never blanked and the button was never attached.
    return true;
}

bool initWiFi() {
  // Connect to WiFi
  WiFi.setAutoReconnect(true);
  WiFi.begin(settings.wifiSsid, settings.wifiPassword);
  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 40) {
    waitServicingEvents(500);
    Serial.print(".");
    attempts++;
  }

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println(F("\nWiFi connected"));
    display.println(F("WiFi Connected!"));
    display.display();
    delay(1000);

    return true;
  } else {
    Serial.println("\nWiFi connection failed");
    display.println(F("WiFi Failed!"));
    display.println(F("Check credentials"));
    display.display();
    return false;
  }
}


// Reconnect if the WiFi has dropped. The ESP32's own automatic reconnect gives
// up after some kinds of disconnection (a router restart, for one), which
// left the lamp offline for good: the clock kept running from its own timer,
// but every daily fetch failed.
bool ensureWiFi() {
  if (WiFi.status() == WL_CONNECTED) return true;
  Serial.printf("WiFi: not connected (status %d), reconnecting\n",
                (int)WiFi.status());
  WiFi.disconnect();
  WiFi.begin(settings.wifiSsid, settings.wifiPassword);
  for (int i = 0; i < 40 && WiFi.status() != WL_CONNECTED; ++i) {
    waitServicingEvents(500);
  }
  const bool ok = WiFi.status() == WL_CONNECTED;
  Serial.println(ok ? "WiFi: reconnected" : "WiFi: still not connected");
  return ok;
}

// Today's moon data could not be fetched: show "No Data" rather than leave
// yesterday's on screen. Redrawn only on the change, not on every retry.
static void showNoData() {
  MS.fresh = false;
  if (noDataShown) return;
  noDataShown = true;
  updateDataDisplay();
}

// The daily refresh: time, moon table and firmware check, then the moon data.
// Each part records its success, so only what failed is tried again.
void dailyRefresh(int today) {
  lastDailyAttempt = millis();
  lastAttemptDay = today;
  Serial.println("Daily refresh");
  if (!ensureWiFi()) {
    Serial.println("Daily refresh: no network, will retry in 10 minutes");
    if (moonDataDay != today) showNoData();
    return;
  }
  updateNTPTime();
  if (githubDay != today) {
    refreshFromGitHub();
    githubDay = today;   // both parts cope with failure and run again tomorrow
  }
  if (moonDataDay != today) {
    if (fetchMoonstruckData(MS)) {
      moonDataDay = today;
      noDataShown = false;
      updateDataDisplay();
      // The phase may have changed, so the ring has to follow it.
      setChamberLamps();
    } else {
      showNoData();
      Serial.println("Daily refresh: moon data failed, will retry in 10 minutes");
    }
  }
}

bool updateNTPTime() {
  // initialize time via NTP
  configTzTime(settings.timeZone, ntpServer);
  // Wait for time to be set (short loop)
  struct tm timeinfo;
  int trials = 0;
  while (!getLocalTime(&timeinfo) && trials++ < 20) {
    waitServicingEvents(200);
  }
  if (trials >= 20) {
    Serial.println("Warning: NTP sync failed — minute alignment will be relative to boot.");
    return false;
  } else {
    Serial.println("NTP time obtained.");
    return true;
  }
}

bool initDisplay() {

  display.init(115200);
  display.setRotation(1);
  display.setFont(primaryFont);
  display.setTextColor(INK);
  // init() leaves the buffer white; start from the background colour so the
  // WiFi status message is readable and the first refresh is not a white flash.
  display.fillScreen(PAPER);
  display.setCursor(0, primaryFontBaseline);
  Serial.println("Display initialized.");
  return true;

}

bool initAPIService() {
  MS.fresh = false;
  fetchMoonstruckData(MS);
  Serial.println("API Service initialized.");
  return true;
}

bool initTimers() {

  // The queue itself is created in setup(); this only starts the minute timer.
  if (timerQueue == NULL) {
      Serial.println("Event queue missing");
      return false;
  }

  // Find time until the next minute
  time_t now = time(nullptr);
  struct tm tm_now;
  localtime_r(&now, &tm_now);

  int seconds_past_minute = tm_now.tm_sec;
  int64_t delay_us = (60 - seconds_past_minute) * 1000000LL;

  // Fire an event at the next minute boundary. That event will adjust the delay for future events
  const esp_timer_create_args_t minuteArgs = {
      .callback = &minuteCb,
      .arg = nullptr,
      .dispatch_method = ESP_TIMER_TASK,
      .name = "minute_timer"
  };

  esp_timer_create(&minuteArgs, &minute_timer);
  esp_timer_start_once(minute_timer, delay_us);  // On first call, it will be scheduled periodically

  // Midnight timer: calculate delay until next midnight
/*   localtime_r(&now, &tm_now);
  tm_now.tm_hour = 0;
  tm_now.tm_min = 0;
  tm_now.tm_sec = 0;
  time_t next_midnight = mktime(&tm_now) + 24*3600;
  delay_us = (next_midnight - now) * 1000000LL;

  const esp_timer_create_args_t midnightArgs = {
      .callback = &midnightCb,
      .arg = nullptr,
      .dispatch_method = ESP_TIMER_TASK,
      .name = "midnight_timer"
  };
  esp_timer_create(&midnightArgs, &midnight_timer);
  esp_timer_start_once(midnight_timer, delay_us); */

  Serial.println("Timer queue initialized.");
  return true;
}

// Button debounce: poll the pin every 10 ms and change state only after four
// identical samples in a row (40 ms). Contact bounce lasts a few milliseconds,
// so it can never produce four matching samples - on press or on release.
//
// Two interrupt-driven versions came before this and both double-counted. A
// 200 ms lockout after each press let release bounce through whenever the
// button was held longer than that; an edge-timing check could still mistake a
// release for a press if the pin happened to read LOW when the interrupt ran.
// Polling has neither problem.
//
// The callback runs in the esp_timer task, not an ISR, so it uses the normal
// queue API and may call digitalRead freely.
static esp_timer_handle_t buttonTimer = nullptr;
static uint8_t  buttonHistory = 0xFF;    // last 8 samples, 1 = released (HIGH)
static bool     buttonDown    = false;   // debounced state
static int      buttonLastRaw = HIGH;

void buttonPollCb(void* arg) {
    const int raw = digitalRead(BUTTON_GPIO);
    if (raw != buttonLastRaw) {
        buttonRawChanges++;               // every raw change, bounce included
        buttonLastRaw = raw;
    }
    buttonHistory = (uint8_t)((buttonHistory << 1) | (raw == HIGH ? 1 : 0));

    if (!buttonDown && (buttonHistory & 0x0F) == 0x00) {
        buttonDown = true;                // a real press: post it
        buttonPressCount++;
        if (timerQueue != NULL) {
            EventType evt = BUTTON_PRESS;
            xQueueSend(timerQueue, &evt, 0);
        }
    } else if (buttonDown && (buttonHistory & 0x0F) == 0x0F) {
        buttonDown = false;               // released; ready for the next press
    }
}

bool initGPIOPins() {
  // Set the button pin to pullup
  pinMode(BUTTON_GPIO, INPUT_PULLUP);
  delay(2);   // let the internal pull-up settle before sampling
  Serial.printf("Button pin D2 at rest: %s (expect HIGH/open for a momentary"
                " switch; LOW means held closed or shorted to GND)\n",
                digitalRead(BUTTON_GPIO) == LOW ? "LOW" : "HIGH");
  const esp_timer_create_args_t buttonArgs = {
      .callback = &buttonPollCb,
      .arg = nullptr,
      .dispatch_method = ESP_TIMER_TASK,
      .name = "button_poll"
  };
  esp_timer_create(&buttonArgs, &buttonTimer);
  esp_timer_start_periodic(buttonTimer, 10 * 1000);   // every 10 ms
  // Bring up the WS2812B ring. It starts blanked, matching the old behaviour of
  // driving all four chambers LOW.
  moonLedsBegin();

  return true;
}



void setChamberLamps() {
  // The per-phase bank pattern lives in MOON_PHASE_LEVELS in moon_leds.cpp and
  // reproduces the original four-chamber logic exactly. All this has to do is
  // hand over the phase, the colour (if any), and whether the lamp is on.
  uint32_t rgb = 0;
  const char* name = nullptr;
  const bool tinted = currentMoonColour(&rgb, &name);
  if (tinted) Serial.printf("Moon colour: %s Moon\n", name);
  moonLedsApply(MS.moon_phase, tinted, rgb);
  moonLedsSetEnabled(lamp_on);
  moonLedsLogState();
}

// The colour rule (colour while waxing and at full, white while waning) lives
// in moon_table.cpp so the moon_preview test program uses exactly the same
// logic. Returns false for white.
bool currentMoonColour(uint32_t* rgb, const char** name) {
  return moonTableColourForPhase(MS.moon_phase, (uint64_t)time(nullptr) * 1000ULL,
                                 rgb, name);
}

// Daily: fetch the latest moon table from GitHub, then check for a firmware
// release. An installed update restarts the lamp and does not return.
void refreshFromGitHub() {
  moonTableRefresh();
  if (settings.autoUpdate) {
    otaCheckAndUpdate();
  } else {
    Serial.println("Firmware updates are switched off in settings");
  }
}

void showError(const String& msg) {
  display.fillScreen(PAPER);
  display.setCursor(0, primaryFontBaseline);
  display.setTextSize(1);
  display.setTextColor(INK);

  // Print each line separately if multi-line
  int start = 0;
  while (true) {
    int nl = msg.indexOf('\n', start);
    if (nl == -1) {
      display.println(msg.substring(start));
      break;
    }
    display.println(msg.substring(start, nl));
    start = nl + 1;
  }

  display.display();
}

void updateTimeDisplay(){

  char time_str[20];
  struct tm timeinfo;
  getLocalTime(&timeinfo);

   // Convert to 12-hour time
  int hour12 = timeinfo.tm_hour % 12;
  if (hour12 == 0) hour12 = 12;  // midnight or noon → 12
  const char* ampm = (timeinfo.tm_hour < 12) ? "AM" : "PM";
  snprintf(time_str, sizeof(time_str),
           "%02d/%02d/%04d  %d:%02d %s",
           timeinfo.tm_mon + 1,
           timeinfo.tm_mday,
           timeinfo.tm_year + 1900,
           hour12,
           timeinfo.tm_min,
           ampm);

  int16_t tbx, tby; uint16_t tbw, tbh;
  display.getTextBounds(time_str, 0, 0, &tbx, &tby, &tbw, &tbh);
  // center the bounding box by transposition of the origin:
  uint16_t x = ((display.width() - tbw) / 2);
  //uint16_t y = ((display.height() - tbh) / 2) - tby;

  display.setPartialWindow(
      0,                  // x
      0,                  // y (top of screen)
      SCREEN_WIDTH,       // width
      TIME_BAR_HEIGHT     // height
    );

  display.firstPage();
  do
  {
    display.fillScreen(PAPER);
    display.setCursor(x, primaryFontBaseline);
    display.print(time_str);
  }
  while (display.nextPage());
}


// Offset of the LAST of the three event lines from the bottom of the screen.
// Negative, because setCursor() y is the glyph BASELINE for a custom font, so
// this has to be inset from the edge rather than past it. With PRIMARY_FONT
// descenders reaching baseline+4 and the last usable row being SCREEN_HEIGHT-1
// (121), the final baseline must be <= 117 - hence -5.
// It was +5, putting that baseline at 127 and clipping the zodiac line.
static const int16_t BOTTOM_OFFSET = -5;
void updateDataDisplay(){

/*   display.setPartialWindow(
      0,                    // x
      TIME_BAR_HEIGHT +1 ,  // y (bottom of time window)
      SCREEN_WIDTH,       // width
      SCREEN_HEIGHT    // height
    ); */

  // We do want to do a daily full screen refresh to deal with potential ghosting 
  // caused by partial refreshes. This doesn't change the cursor location anyway
  display.setFullWindow(); // using setFullWindow causes a daily full screen refresh 
  display.firstPage();
  do
  {
    display.fillScreen(PAPER);

    // Check to see if the data is fresh/valid
    if (!MS.fresh) {
      display.setFont(largeFont);
      int16_t tbx, tby; uint16_t tbw, tbh;
      display.getTextBounds("No Data", 0, 0, &tbx, &tby, &tbw, &tbh);
      // center the bounding box by transposition of the origin:
      uint16_t x = ((display.width() - tbw) / 2) - tbx;
      display.setCursor(x, TIME_BAR_HEIGHT + largeFontBaseline);
      display.print("No Data");
      display.setFont(primaryFont);

    } else {
    
      // Display the phase of the moon, centered in larger type
      display.setFont(largeFont);
      int16_t tbx, tby; uint16_t tbw, tbh;
      display.getTextBounds( phaseToString(MS.moon_phase), 0, 0, &tbx, &tby, &tbw, &tbh);
      // center the bounding box by transposition of the origin:
      uint16_t x = ((display.width() - tbw) / 2) - tbx;
      display.setCursor(x, TIME_BAR_HEIGHT + largeFontBaseline);
      display.print(phaseToString(MS.moon_phase));
      display.setFont(primaryFont);
      

      // Display a centralized image of the current moon phase
      displayMoonPhase();

      // Add Moon rise and set time and icons
      display.setCursor(0 , MOON_CENTER_Y  - PRIMARY_FONT_HEIGHT + EVENT_DROP - MOON_EVENT_LIFT);
      display.print("Moon");
      if (strcmp(MS.moon_status,"Always above the horizon") == 0 ) {
          display.setCursor(ARROW_BMP_WIDTH + 12, MOON_CENTER_Y + EVENT_DROP - MOON_EVENT_LIFT);
          display.print("Above");
          display.setCursor(ARROW_BMP_WIDTH + 2 , MOON_CENTER_Y  + PRIMARY_FONT_HEIGHT + EVENT_DROP - MOON_EVENT_LIFT);
          display.print("Horizon");

      } else if (strcmp(MS.moon_status,"Always below the horizon") == 0 ) {
          display.setCursor(ARROW_BMP_WIDTH + 12, MOON_CENTER_Y + EVENT_DROP - MOON_EVENT_LIFT);
          display.print("Below");
          display.setCursor(ARROW_BMP_WIDTH + 2, MOON_CENTER_Y  + PRIMARY_FONT_HEIGHT + EVENT_DROP - MOON_EVENT_LIFT);
          display.print("Horizon");
      } else {
          const uint8_t* firstBMP = nullptr;    // Pointer to the top bitmap to be displayed
          const char* firstTime = nullptr;      // Pointer to the top time to be displayed
          const uint8_t* secondBMP = nullptr;   // Pointer to the bootm bitmap to be displayed
          const char* secondTime = nullptr;     // Pointer to the bottom time to be displayed
          bool secondLine = false;        // true indicates hat there are two events to list

          if (strcmp(MS.moonrise,"-:-") != 0 ) {
            if (strcmp(MS.moonset,"-:-") != 0 ) {
              if (strcmp(MS.moonrise,MS.moonset) < 0 ) {
                // Moonrise before Moonset
                  firstBMP = UP_ARROW_BITS;
                  firstTime = MS.moonrise;
                  secondBMP = DOWN_ARROW_BITS;
                  secondTime = MS.moonset;
                  secondLine = true;
              } else {
                // Moonset before Moonrise
                  firstBMP = DOWN_ARROW_BITS;
                  firstTime = MS.moonset;
                  secondBMP = UP_ARROW_BITS;
                  secondTime = MS.moonrise;
                  secondLine = true;
              }
            } else {
              // No moonset, bu there is a moonrise
                  firstBMP = UP_ARROW_BITS;
                  firstTime = MS.moonrise;
            }
          } else {
            // No moonrise
            if (strcmp(MS.moonset,"-:-") != 0 ) {
              // No moonrise but there is a moonset
              firstBMP = DOWN_ARROW_BITS;
              firstTime = MS.moonset;
            } else {
              // Unexpected situation - no moonrise set, no moonset set, no known moonstatus
              // Do nothing at this point.
            }
          }
          // Print the bitmaps and times that have been defined.
          // The "unexpected situation" branch above leaves these null, so they
          // must be checked - drawBitmap/print would dereference them.
          if (firstBMP != nullptr) {
            display.drawBitmap(
            1, 
            MOON_CENTER_Y - ARROW_BMP_HEIGHT + EVENT_DROP - MOON_EVENT_LIFT + 2, 
            firstBMP,
            ARROW_BMP_WIDTH,
            ARROW_BMP_HEIGHT,
            INK);
          }

          if (firstTime != nullptr) {
            display.setCursor(ARROW_BMP_WIDTH + 2, MOON_CENTER_Y + EVENT_DROP - MOON_EVENT_LIFT);
            display.print(firstTime);
          }

          if (secondLine) {
            display.drawBitmap(
              1, 
              MOON_CENTER_Y + EVENT_DROP - MOON_EVENT_LIFT + 4, 
              secondBMP,
              ARROW_BMP_WIDTH,
              ARROW_BMP_HEIGHT,
              INK);

            display.setCursor(ARROW_BMP_WIDTH + 2 , MOON_CENTER_Y  + PRIMARY_FONT_HEIGHT + EVENT_DROP - MOON_EVENT_LIFT);
            display.print(secondTime);
          }
      }
    
      
        // Add Sun rise and set time and icons
      display.setCursor(218 , MOON_CENTER_Y  - PRIMARY_FONT_HEIGHT + EVENT_DROP);
      display.print("Sun");
              // Print the bitmaps and times that have been defined
      display.drawBitmap(
      240, 
      MOON_CENTER_Y - ARROW_BMP_HEIGHT + EVENT_DROP + 2, 
      UP_ARROW_BITS,
      ARROW_BMP_WIDTH,
      ARROW_BMP_HEIGHT,
      INK);
      
      display.getTextBounds(MS.sunrise, 0, 0, &tbx, &tby, &tbw, &tbh);
      display.setCursor(235 - tbw , MOON_CENTER_Y  + EVENT_DROP);
      display.print(MS.sunrise);

      display.drawBitmap(
      240, 
      MOON_CENTER_Y + EVENT_DROP + 2, 
      DOWN_ARROW_BITS,
      ARROW_BMP_WIDTH,
      ARROW_BMP_HEIGHT,
      INK);
      
      display.getTextBounds(MS.sunset, 0, 0, &tbx, &tby, &tbw, &tbh);
      display.setCursor(235 - tbw , MOON_CENTER_Y  + PRIMARY_FONT_HEIGHT  + EVENT_DROP);
      display.print(MS.sunset);

      // Display the next moon event on three lines below the moon.
      // moonTableNext() returns nullptr once the clock passes the last entry in
      // the moon table (add more rows to moon_table.json on GitHub), or if the
      // clock is wrong. Say so rather than crashing.
      const MoonEvent* next = moonTableNext((uint64_t)time(nullptr) * 1000ULL);
      if (next == nullptr) {
        const char* msg = "No further events";
        display.getTextBounds(msg, 0, 0, &tbx, &tby, &tbw, &tbh);
        display.setCursor((SCREEN_WIDTH - tbw) / 2,
                          (int16_t)SCREEN_HEIGHT + BOTTOM_OFFSET - (int16_t)PRIMARY_FONT_HEIGHT);
        display.print(msg);
        continue;   // skip the event block; the paging loop below still runs
      }

      char name_str[22];
      snprintf(name_str, sizeof(name_str),
              "%s %s Moon",
              next->phase,
              next->name
              );

      char time_str[25];
      char local_date[8], local_time[10];
      moonEventLocalDate(*next, local_date, sizeof(local_date));
      moonEventLocalTime(*next, local_time, sizeof(local_time));

      switch (getRelativeDay(next->utcMillis)) {
        case DAY_TODAY:
          snprintf(time_str, sizeof(time_str), "Today %s", local_time);
          break;

        case DAY_TOMORROW:
          snprintf(time_str, sizeof(time_str), "Tomorrow %s", local_time);
          break;

        default:
          snprintf(time_str, sizeof(time_str), "%s %s", local_date, local_time);
          break;
      }
  
      char zodiac_str[50];
      snprintf(zodiac_str, sizeof(zodiac_str),
            "in %s",
            next->zodiac
            );

      display.getTextBounds(name_str, 0, 0, &tbx, &tby, &tbw, &tbh);
      u16_t name_w = tbw;

      display.getTextBounds(time_str, 0, 0, &tbx, &tby, &tbw, &tbh);
      u16_t time_w = tbw;
      
      display.getTextBounds(zodiac_str, 0, 0, &tbx, &tby, &tbw, &tbh);
      u16_t zodiac_w = tbw;


      display.setCursor((SCREEN_WIDTH - name_w) /2 , (int16_t)SCREEN_HEIGHT + BOTTOM_OFFSET - (int16_t)(PRIMARY_FONT_HEIGHT * 2));
      display.print(name_str);
      display.setCursor((SCREEN_WIDTH - time_w) /2 , (int16_t)SCREEN_HEIGHT + BOTTOM_OFFSET - (int16_t)PRIMARY_FONT_HEIGHT );
      display.print(time_str);
      display.setCursor((SCREEN_WIDTH - zodiac_w) /2 , (int16_t)SCREEN_HEIGHT + BOTTOM_OFFSET);
      display.print(zodiac_str);
    }
  }
  while (display.nextPage());
}


void displayMoonPhase() {

  Serial.print("Displaying moon phase: ");
  Serial.println(phaseToString(MS.moon_phase));

  // All moon images start with a filled in circle
  display.fillCircle(MOON_CENTER_X, MOON_CENTER_Y, MOON_RADIUS, INK);

  switch(MS.moon_phase) {
   case(NEW_MOON):
    // Draw a smaller black circle inside of the moon
    display.fillCircle(MOON_CENTER_X, MOON_CENTER_Y, MOON_RADIUS -2 , PAPER);
    break;
  case (WAXING_CRESCENT):
    // Draw a larger black circle to the left
    display.fillCircle(MOON_CENTER_X - 10, MOON_CENTER_Y, MOON_RADIUS + 1, PAPER);
    break;
  case(FIRST_QUARTER):
    // Draw a black rectangle that blocks the left half
    display.fillRect(
        MOON_CENTER_X - MOON_RADIUS, 
        MOON_CENTER_Y - MOON_RADIUS, 
        MOON_RADIUS,
        MOON_RADIUS * 2 + 1,
        PAPER);
      break;
  case(WAXING_GIBBOUS):
    // Mask out the left side of the moon
    display.drawBitmap(
        MOON_CENTER_X - MOON_RADIUS - 1, 
        MOON_CENTER_Y - MOON_RADIUS, 
        WAX_GIB_MASK_BITS,
        GIB_MASK_WIDTH,
        GIB_MASK_HEIGHT,
        PAPER);
    break;
  case(WANING_GIBBOUS):
    // Mask out the right side of the moon
    display.drawBitmap(
        MOON_CENTER_X - MOON_RADIUS, 
        MOON_CENTER_Y - MOON_RADIUS, 
        WAN_GIB_MASK_BITS,
        GIB_MASK_WIDTH,
        GIB_MASK_HEIGHT,
        PAPER);
    break;
  case(WANING_CRESCENT):
    // Draw a larger black circle to the right
    display.fillCircle(MOON_CENTER_X + 10, MOON_CENTER_Y, MOON_RADIUS + 1, PAPER);
    break;
  case(LAST_QUARTER):
    // Draw a black rectangle that blocks the right half
    display.fillRect(
        MOON_CENTER_X + 1, 
        MOON_CENTER_Y - MOON_RADIUS, 
        MOON_RADIUS,
        MOON_RADIUS * 2 + 1,
        PAPER);
    break;
  }
}

bool fetchMoonstruckData(Moonstruck& ms) {

  Serial.println("Fetching Moonstruck data ...");
  char request[150];
  snprintf(request, sizeof(request),
          "%s?apiKey=%s&lat=%f&long=%f&elevation=%d",
          MS_BASE_URL,
          settings.ipgeoKey,
          settings.latitude,
          settings.longitude,
          settings.elevation);

  // Log the request without the key, so serial logs are safe to share.
  Serial.printf("%s?apiKey=<hidden>&lat=%f&long=%f&elevation=%d\n",
                MS_BASE_URL, settings.latitude, settings.longitude,
                settings.elevation);

  HTTPClient http;
  http.setTimeout(5000);  // do NOT leave default
  http.begin(request);
  yield();
  int httpCode = http.GET();
  yield();

  if (httpCode != HTTP_CODE_OK)
    {
        http.end();
        Serial.printf("Moonstruck call retuned error code %d\n", httpCode);
        ms.fresh = false;
        return false;
    }


  String payload = http.getString();
  Serial.println("---- RAW RESPONSE ----");
  Serial.println(payload);
  Serial.println("---- END RESPONSE ----"); 

  JsonDocument doc;

  DeserializationError err = deserializeJson(doc, payload);
  if (err) {
    Serial.print("Moonstruck JSON parse failed: ");
    Serial.println(err.c_str());
    http.end();
    return false;
  }

  http.end();

  // Copy out of the document rather than pointing into it - doc dies below.
  JsonVariantConst astro = doc["astronomy"];
  msCopyField(ms.sunrise,     sizeof(ms.sunrise),     astro["sunrise"]);
  msCopyField(ms.sunset,      sizeof(ms.sunset),      astro["sunset"]);
  msCopyField(ms.moonrise,    sizeof(ms.moonrise),    astro["moonrise"]);
  msCopyField(ms.moonset,     sizeof(ms.moonset),     astro["moonset"]);
  msCopyField(ms.moon_status, sizeof(ms.moon_status), astro["moon_status"], "-");
  ms.moon_phase  = stringToPhase(astro["moon_phase"]);
  ms.fresh       = true; 
  return true;

}

RelativeDay getRelativeDay(uint64_t eventUtcMillis) {
  time_t now = time(nullptr);

  struct tm now_tm;
  localtime_r(&now, &now_tm);

  // Normalize "today" to local midnight
  now_tm.tm_hour = 0;
  now_tm.tm_min  = 0;
  now_tm.tm_sec  = 0;
  time_t today_midnight = mktime(&now_tm);

  time_t event_time = eventUtcMillis / 1000;

  struct tm event_tm;
  localtime_r(&event_time, &event_tm);

  event_tm.tm_hour = 0;
  event_tm.tm_min  = 0;
  event_tm.tm_sec  = 0;
  time_t event_midnight = mktime(&event_tm);

  int day_diff = (event_midnight - today_midnight) / 86400;

  if (day_diff == 0) return DAY_TODAY;
  if (day_diff == 1) return DAY_TOMORROW;
  return DAY_OTHER;
}