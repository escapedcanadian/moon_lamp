#ifndef MOON_TABLE_H
#define MOON_TABLE_H

#include <Arduino.h>
#include "moon_phase.h"

// ---------------------------------------------------------------------------
// The table of new and full moons, and the colour of each named moon.
//
// Source of truth is moon_table.json at the root of the GitHub repository
// (escapedcanadian/moon_lamp). The lamp loads, in order of preference:
//   1. a copy downloaded from GitHub and saved to flash (LittleFS), or
//   2. the copy built into the firmware at compile time (same file).
// moonTableRefresh() downloads the latest version once a day; a download that
// fails to parse is discarded, so a typo on GitHub cannot break the lamp.
// ---------------------------------------------------------------------------

struct MoonEvent {
  uint64_t utcMillis;   // UTC, ms since the Unix epoch
  char     phase[5];    // "New" or "Full"
  char     name[16];    // "Harvest", "Hunter's", "Blue" ...
  char     zodiac[12];  // "Aries" ...
};

// Mount the filesystem and load the best available table. Call once at boot.
void moonTableBegin();

// Download moon_table.json from GitHub; if it parses, save it and use it.
// Needs WiFi. Returns true if a new table is now in use.
bool moonTableRefresh();

// First event strictly after nowMs, or nullptr if the table has run out.
const MoonEvent* moonTableNext(uint64_t nowMs);

// The next full moon after nowMs, or nullptr.
const MoonEvent* moonTableNextFull(uint64_t nowMs);

// The full moon closest in time to nowMs (past or future), or nullptr.
const MoonEvent* moonTableNearestFull(uint64_t nowMs);

// Colour for a moon name as 0xRRGGBB. Returns false if the table has none,
// meaning that moon shows as plain white.
bool moonTableColour(const char* name, uint32_t* rgb);

// The lamp's colour rule. A moon's colour shows while it waxes toward full
// (the colour of the full moon it is growing toward) and on the full moon
// itself (the closest full moon); the new moon and the waning phases are
// plain white. Returns true with the colour and that moon's name, or false
// for white. *name is set to the moon considered even when it returns false
// (nullptr for phases that never take a colour).
bool moonTableColourForPhase(MoonPhase phase, uint64_t nowMs,
                             uint32_t* rgb, const char** name);

// Direct access to the events in time order, for tools that walk the table.
const MoonEvent* moonTableAt(size_t i);

// Where the table in use came from ("GitHub (cached)", "built-in") and how
// many events it holds - for the serial log.
const char* moonTableSource();
size_t moonTableCount();

// Local (Pacific) date and time of an event for the display: "Dec 23" and
// "5:28 PM". Uses the TZ set in setup().
void moonEventLocalDate(const MoonEvent& e, char* buf, size_t len);
void moonEventLocalTime(const MoonEvent& e, char* buf, size_t len);

#endif // MOON_TABLE_H
