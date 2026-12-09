#ifndef MOONSTRUCK_H
#define MOONSTRUCK_H

#include <Arduino.h>
#include <ArduinoJson.h>
#include <HTTPClient.h>

// Field buffer sizes. The string fields are stored as fixed char arrays rather
// than const char* because the JSON document they are parsed from is a local
// in parseMoonStruck(); pointers into it dangle the moment it returns.
#define MOONSTRUCK_DATE_LEN   12   // "2020-12-28"
#define MOONSTRUCK_TIME_LEN   16   // "13:08:16.127"
#define MOONSTRUCK_CLOCK_LEN   8   // "07:17", or "-" when the body never sets
#define MOONSTRUCK_STATUS_LEN  8   // "-"

class MoonStruck
{
  public:
    MoonStruck();
    virtual ~MoonStruck();

    // Returns 0 on success, non-zero on failure. Field contents are only
    // meaningful after a call that returned 0.
    int parseMoonStruck(char* _KEY, float _LAT, float _LON);

    //Variables
    float location_latitude; // 39.953728
    float location_longitude; // -74.197922

    char date[MOONSTRUCK_DATE_LEN]; // "2020-12-28"
    char current_time[MOONSTRUCK_TIME_LEN]; // "13:08:16.127"
    char sunrise[MOONSTRUCK_CLOCK_LEN]; // "07:17"
    char sunset[MOONSTRUCK_CLOCK_LEN]; // "16:39"
    char sun_status[MOONSTRUCK_STATUS_LEN]; // "-"
    char solar_noon[MOONSTRUCK_CLOCK_LEN]; // "11:58"
    char day_length[MOONSTRUCK_CLOCK_LEN]; // "09:22"
    float sun_altitude; // 24.772448087739075
    float sun_distance; // 147116479.53624782
    float sun_azimuth; // 197.6059572088118
    char moonrise[MOONSTRUCK_CLOCK_LEN]; // "15:29"
    char moonset[MOONSTRUCK_CLOCK_LEN]; // "05:56"
    char moon_status[MOONSTRUCK_STATUS_LEN]; // "-"
    float moon_altitude; // -18.923851294326536
    float moon_distance; // 397569.6133900794
    float moon_azimuth; // 33.592474665393695
    float moon_parallactic_angle; // -17.897918830310246


  protected:

  private:

    // Copy a string field out of the parsed document into a fixed buffer,
    // always NUL-terminated. Missing fields become "".
    static void copyField(char* dest, size_t destLen, JsonVariantConst value);

char moonURL[200];

};

#endif // MOONSTRUCK_H
