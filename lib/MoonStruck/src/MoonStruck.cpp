#include "MoonStruck.h"

MoonStruck::MoonStruck()
{
  // Start with every field empty/zeroed so callers never read uninitialised
  // memory if they use the object before a successful parse.
  location_latitude = 0.0f;
  location_longitude = 0.0f;
  sun_altitude = 0.0f;
  sun_distance = 0.0f;
  sun_azimuth = 0.0f;
  moon_altitude = 0.0f;
  moon_distance = 0.0f;
  moon_azimuth = 0.0f;
  moon_parallactic_angle = 0.0f;

  date[0] = '\0';
  current_time[0] = '\0';
  sunrise[0] = '\0';
  sunset[0] = '\0';
  sun_status[0] = '\0';
  solar_noon[0] = '\0';
  day_length[0] = '\0';
  moonrise[0] = '\0';
  moonset[0] = '\0';
  moon_status[0] = '\0';
  moonURL[0] = '\0';
}


void MoonStruck::copyField(char* dest, size_t destLen, JsonVariantConst value)
{
  const char* src = value.as<const char*>();
  if (src == nullptr)
  {
    dest[0] = '\0';
    return;
  }
  strncpy(dest, src, destLen - 1);
  dest[destLen - 1] = '\0';
}


int MoonStruck::parseMoonStruck(char* _KEY, float _LAT, float _LON)
{
  snprintf(moonURL, sizeof(moonURL),
           "https://api.ipgeolocation.io/astronomy?apiKey=%s&lat=%f&long=%f",
           _KEY, _LAT, _LON);

  HTTPClient http;
  if (!http.begin(moonURL))
  {
    return 3;
  }

  int httpCode = http.GET();

  if (httpCode > 399)
  {
    http.end();
    return (httpCode == 404) ? 4 : 5;
  }

  if (httpCode <= 0)
  {
    // Transport-level failure; httpCode is a negative HTTPClient error.
    http.end();
    return 6;
  }

  // ArduinoJson 7: JsonDocument grows as needed, so there is no capacity to
  // guess at. Strings are copied into the document, and from there into the
  // fixed member buffers below, so nothing escapes this scope by pointer.
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, http.getString());
  http.end();

  if (err)
  {
    return 7;
  }

  location_latitude = doc["location"]["latitude"] | 0.0f; // 39.953728
  location_longitude = doc["location"]["longitude"] | 0.0f; // -74.197922

  copyField(date, sizeof(date), doc["date"]); // "2020-12-28"
  copyField(current_time, sizeof(current_time), doc["current_time"]); // "13:08:16.127"
  copyField(sunrise, sizeof(sunrise), doc["sunrise"]); // "07:17"
  copyField(sunset, sizeof(sunset), doc["sunset"]); // "16:39"
  copyField(sun_status, sizeof(sun_status), doc["sun_status"]); // "-"
  copyField(solar_noon, sizeof(solar_noon), doc["solar_noon"]); // "11:58"
  copyField(day_length, sizeof(day_length), doc["day_length"]); // "09:22"
  sun_altitude = doc["sun_altitude"] | 0.0f; // 24.772448087739075
  sun_distance = doc["sun_distance"] | 0.0f; // 147116479.53624782
  sun_azimuth = doc["sun_azimuth"] | 0.0f; // 197.6059572088118
  copyField(moonrise, sizeof(moonrise), doc["moonrise"]); // "15:29"
  copyField(moonset, sizeof(moonset), doc["moonset"]); // "05:56"
  copyField(moon_status, sizeof(moon_status), doc["moon_status"]); // "-"
  moon_altitude = doc["moon_altitude"] | 0.0f; // -18.923851294326536
  moon_distance = doc["moon_distance"] | 0.0f; // 397569.6133900794
  moon_azimuth = doc["moon_azimuth"] | 0.0f; // 33.592474665393695
  moon_parallactic_angle = doc["moon_parallactic_angle"] | 0.0f; // -17.897918830310246

  return 0;
}


MoonStruck::~MoonStruck()
{
  //dtor
}
