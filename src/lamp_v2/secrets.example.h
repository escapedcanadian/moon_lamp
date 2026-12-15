// Copy this file to secrets.h (same folder) and fill in your values.
// secrets.h is listed in .gitignore and must never be committed.
//
// A USB-flashed build that includes secrets.h saves these into the lamp's
// settings memory at boot; firmware installed over the air afterwards reads
// them from there. See settings.h.
#pragma once

#define SECRET_WIFI_SSID     "your-network-name"
#define SECRET_WIFI_PASSWORD "your-wifi-password"
#define SECRET_IPGEO_KEY     "your-ipgeolocation-api-key"

// Optional display style: 1 = white on black, 0 = black on white. Leave it
// out to keep whatever the lamp has stored (white on black if nothing is).
#define SECRET_DARK_BACKGROUND 1
