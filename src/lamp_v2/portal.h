#ifndef PORTAL_H
#define PORTAL_H

#include <Arduino.h>

// ---------------------------------------------------------------------------
// Settings page.
//
// The lamp starts its own WPA2 WiFi network (MoonLamp-xxxx, with a fresh random
// password each time) and serves a page at http://192.168.4.1 for changing
// everything in LampSettings. Phones usually open it by themselves on joining,
// as with hotel WiFi.
//
// portalRun() returns when the settings are saved, when "Close" is pressed, or
// once nobody has been connected for `idleMs`.
// ---------------------------------------------------------------------------

struct PortalInfo {
  char ssid[20];
  char password[12];
};

// Start the network and the web server. Fills in the name and password to
// show on the display.
void portalStart(PortalInfo& info);

// Serve the page until done (see above). `service` is called between polls
// with a wait in ms - pass waitServicingEvents so the button keeps working.
// Returns true if settings were saved.
bool portalRun(uint32_t idleMs, void (*service)(uint32_t));

// Shut the network and the web server down, leaving WiFi in station mode.
void portalStop();

#endif // PORTAL_H
