#ifndef OTA_H
#define OTA_H

#include <Arduino.h>

// ---------------------------------------------------------------------------
// Over-the-air firmware updates from GitHub Releases.
//
// Each release (built by .github/workflows/release.yml when a v* tag is
// pushed) carries two assets: firmware.bin and version.txt. The lamp reads
// version.txt from the latest release and, if it is newer than FW_VERSION,
// downloads firmware.bin over HTTPS, writes it to the spare app partition and
// restarts into it. Certificates are checked against github_ca.h.
// ---------------------------------------------------------------------------

// Check for, and install, a newer release. Needs WiFi. Returns only if no
// update was installed (an installed update restarts the lamp).
void otaCheckAndUpdate();

#endif // OTA_H
