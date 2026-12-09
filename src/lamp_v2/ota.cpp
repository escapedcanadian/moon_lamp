#include "ota.h"

#include <HTTPClient.h>
#include <HTTPUpdate.h>
#include <WiFiClientSecure.h>

#include "github_ca.h"
#include "version.h"

// "latest/download" always redirects to the newest non-draft release's asset.
static const char* VERSION_URL =
    "https://github.com/escapedcanadian/moon_lamp/releases/latest/download/version.txt";
static const char* FIRMWARE_URL =
    "https://github.com/escapedcanadian/moon_lamp/releases/latest/download/firmware.bin";

// Parse "1.2.3" (optionally "v1.2.3"). Missing parts count as 0.
static void parseVersion(const char* s, int v[3]) {
  v[0] = v[1] = v[2] = 0;
  if (s == nullptr) return;
  if (*s == 'v' || *s == 'V') s++;
  sscanf(s, "%d.%d.%d", &v[0], &v[1], &v[2]);
}

static bool isNewer(const char* remote, const char* local) {
  int r[3], l[3];
  parseVersion(remote, r);
  parseVersion(local, l);
  for (int i = 0; i < 3; i++) {
    if (r[i] != l[i]) return r[i] > l[i];
  }
  return false;
}

void otaCheckAndUpdate() {
  WiFiClientSecure client;
  client.setCACert(GITHUB_ROOT_CA);

  String remote;
  {
    HTTPClient http;
    http.setTimeout(10000);
    http.setFollowRedirects(HTTPC_FORCE_FOLLOW_REDIRECTS);
    if (!http.begin(client, VERSION_URL)) {
      Serial.println("Update check: could not start request");
      return;
    }
    const int code = http.GET();
    if (code != HTTP_CODE_OK) {
      // 404 simply means no release has been published yet.
      Serial.printf("Update check: no release found (%d)\n", code);
      http.end();
      return;
    }
    remote = http.getString();
    http.end();
  }
  remote.trim();

  if (!isNewer(remote.c_str(), FW_VERSION)) {
    Serial.printf("Update check: running %s, latest release %s - up to date\n",
                  FW_VERSION, remote.c_str());
    return;
  }

  Serial.printf("Update check: installing %s (running %s) ...\n", remote.c_str(), FW_VERSION);
  httpUpdate.setFollowRedirects(HTTPC_FORCE_FOLLOW_REDIRECTS);
  httpUpdate.rebootOnUpdate(true);
  const t_httpUpdate_return ret = httpUpdate.update(client, FIRMWARE_URL);

  // Only reached if the update did not install (success restarts the lamp).
  if (ret == HTTP_UPDATE_FAILED) {
    Serial.printf("Update failed (%d): %s\n", httpUpdate.getLastError(),
                  httpUpdate.getLastErrorString().c_str());
  } else if (ret == HTTP_UPDATE_NO_UPDATES) {
    Serial.println("Update: server reported no update");
  }
}
