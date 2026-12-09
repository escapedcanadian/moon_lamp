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
