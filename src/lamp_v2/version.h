// Firmware version. The lamp installs a GitHub release only if its version is
// newer than this, so bump it before tagging a release - the release workflow
// refuses to build a tag (v1.2.0) that does not match the value here.
#pragma once

#define FW_VERSION "1.1.0"
