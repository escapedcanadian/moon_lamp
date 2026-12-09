"""Generate moon_table.json: every new and full moon for a range of years.

Phase times use the algorithm in Jean Meeus, "Astronomical Algorithms"
(2nd ed.), chapter 49, which is good to about a minute. Zodiac signs are the
tropical sign of the Moon's longitude at the event (equal to the Sun's at a new
moon, opposite it at a full moon), using the low-precision solar position from
chapter 25.

Full moons get their traditional names by Pacific-time calendar month, with:
  - Harvest = the full moon closest to the September equinox (September's
    "Corn" if Harvest falls in October), and Hunter's = the one after it;
  - Blue = the second full moon in a calendar month.
Each new moon carries the name of the full moon that follows it, matching the
original hand-made 2026 table.

Usage:  python tools/gen_moon_table.py 2026 2028 > moon_table.json
"""

import json
import math
import sys
from datetime import datetime, timedelta, timezone


def to_pacific(utc):
    """US Pacific local time: PST (UTC-8), PDT (UTC-7) from 02:00 on the second
    Sunday of March to 02:00 on the first Sunday of November - the same rule as
    the firmware's TZ string. Avoids needing the tzdata package on Windows."""
    def nth_sunday(year, month, n):
        d = datetime(year, month, 1)
        d += timedelta(days=(6 - d.weekday()) % 7)
        return d + timedelta(weeks=n - 1)
    y = utc.year
    dst_start = nth_sunday(y, 3, 2).replace(hour=10, tzinfo=timezone.utc)  # 02:00 PST
    dst_end = nth_sunday(y, 11, 1).replace(hour=9, tzinfo=timezone.utc)    # 02:00 PDT
    offset = -7 if dst_start <= utc < dst_end else -8
    return (utc + timedelta(hours=offset)).replace(tzinfo=None)

DELTA_T_SECONDS = 69.2          # TT - UT for 2026-2028
SIGNS = ["Aries", "Taurus", "Gemini", "Cancer", "Leo", "Virgo", "Libra",
         "Scorpio", "Sagittarius", "Capricorn", "Aquarius", "Pisces"]
MONTH_NAMES = {1: "Wolf", 2: "Snow", 3: "Worm", 4: "Pink", 5: "Flower",
               6: "Strawberry", 7: "Buck", 8: "Sturgeon", 9: "Corn",
               10: "Hunter's", 11: "Beaver", 12: "Cold"}

# Colour per moon name, used by the lamp at full strength during the waxing
# half of that moon's cycle (and on the full moon itself). Names missing here
# show as plain moonlight white.
COLOURS = {
    "Wolf": "#C8D6FF", "Snow": "#DCE8FF", "Worm": "#D2A078", "Pink": "#FF96AA",
    "Flower": "#FFAAD2", "Strawberry": "#FF786E", "Buck": "#EBB478",
    "Sturgeon": "#DCBE8C", "Corn": "#FFC85A", "Harvest": "#FFA550",
    "Hunter's": "#FF8C3C", "Beaver": "#D2B496", "Cold": "#BED2FF",
    "Blue": "#96BEFF",
}

sin = lambda d: math.sin(math.radians(d))


def phase_jde(k):
    """Julian Ephemeris Day of the new (k integer) or full (k + 0.5) moon."""
    T = k / 1236.85
    jde = (2451550.09766 + 29.530588861 * k + 0.00015437 * T**2
           - 0.000000150 * T**3 + 0.00000000073 * T**4)
    E = 1 - 0.002516 * T - 0.0000074 * T**2
    M = 2.5534 + 29.10535670 * k - 0.0000014 * T**2 - 0.00000011 * T**3
    Mp = (201.5643 + 385.81693528 * k + 0.0107582 * T**2 + 0.00001238 * T**3
          - 0.000000058 * T**4)
    F = (160.7108 + 390.67050284 * k - 0.0016118 * T**2 - 0.00000227 * T**3
         + 0.000000011 * T**4)
    Om = 124.7746 - 1.56375588 * k + 0.0020672 * T**2 + 0.00000215 * T**3

    full = abs(k - math.floor(k) - 0.5) < 1e-9
    c = (-0.40614, 0.17302, 0.01614, 0.01043, 0.00734, -0.00515, 0.00209) if full \
        else (-0.40720, 0.17241, 0.01608, 0.01039, 0.00739, -0.00514, 0.00208)
    corr = (c[0] * sin(Mp) + c[1] * E * sin(M) + c[2] * sin(2 * Mp)
            + c[3] * sin(2 * F) + c[4] * E * sin(Mp - M)
            + c[5] * E * sin(Mp + M) + c[6] * E * E * sin(2 * M)
            - 0.00111 * sin(Mp - 2 * F) - 0.00057 * sin(Mp + 2 * F)
            + 0.00056 * E * sin(2 * Mp + M) - 0.00042 * sin(3 * Mp)
            + 0.00042 * E * sin(M + 2 * F) + 0.00038 * E * sin(M - 2 * F)
            - 0.00024 * E * sin(2 * Mp - M) - 0.00017 * sin(Om)
            - 0.00007 * sin(Mp + 2 * M) + 0.00004 * sin(2 * Mp - 2 * F)
            + 0.00004 * sin(3 * M) + 0.00003 * sin(Mp + M - 2 * F)
            + 0.00003 * sin(2 * Mp + 2 * F) - 0.00003 * sin(Mp + M + 2 * F)
            + 0.00003 * sin(Mp - M + 2 * F) - 0.00002 * sin(Mp - M - 2 * F)
            - 0.00002 * sin(3 * Mp + M) + 0.00002 * sin(4 * Mp))

    A = [299.77 + 0.107408 * k - 0.009173 * T**2, 251.88 + 0.016321 * k,
         251.83 + 26.651886 * k, 349.42 + 36.412478 * k, 84.66 + 18.206239 * k,
         141.74 + 53.303771 * k, 207.14 + 2.453732 * k, 154.84 + 7.306860 * k,
         34.52 + 27.261239 * k, 207.19 + 0.121824 * k, 291.34 + 1.844379 * k,
         161.72 + 24.198154 * k, 239.56 + 25.513099 * k, 331.55 + 3.592518 * k]
    W = [0.000325, 0.000165, 0.000164, 0.000126, 0.000110, 0.000062, 0.000060,
         0.000056, 0.000047, 0.000042, 0.000040, 0.000037, 0.000035, 0.000023]
    planetary = sum(w * sin(a) for w, a in zip(W, A))
    return jde + corr + planetary


def jd_to_utc(jd):
    return datetime(2000, 1, 1, 12, tzinfo=timezone.utc) + timedelta(days=jd - 2451545.0)


def sun_longitude(jd):
    T = (jd - 2451545.0) / 36525
    L0 = 280.46646 + 36000.76983 * T
    M = 357.52911 + 35999.05029 * T
    C = ((1.914602 - 0.004817 * T) * sin(M) + (0.019993 - 0.000101 * T) * sin(2 * M)
         + 0.000289 * sin(3 * M))
    om = 125.04 - 1934.136 * T
    return (L0 + C - 0.00569 - 0.00478 * sin(om)) % 360


def september_equinox(year):
    """UT of the Sun reaching longitude 180, by bisection."""
    lo = datetime(year, 9, 15, tzinfo=timezone.utc)
    hi = datetime(year, 9, 30, tzinfo=timezone.utc)
    to_jd = lambda d: 2451545.0 + (d - datetime(2000, 1, 1, 12, tzinfo=timezone.utc)).total_seconds() / 86400
    for _ in range(50):
        mid = lo + (hi - lo) / 2
        if sun_longitude(to_jd(mid)) < 180:
            lo = mid
        else:
            hi = mid
    return lo


def events(first_year, last_year):
    out = []
    k = math.floor((first_year - 2000) * 12.3685) - 2
    while True:
        for kk, phase in ((k, "New"), (k + 0.5, "Full")):
            jde = phase_jde(kk)
            utc = jd_to_utc(jde - DELTA_T_SECONDS / 86400)
            utc = (utc + timedelta(seconds=30)).replace(second=0, microsecond=0)
            lon = sun_longitude(jde) + (180 if phase == "Full" else 0)
            out.append({"phase": phase, "utc": utc, "zodiac": SIGNS[int(lon % 360 // 30)]})
        if out[-1]["utc"].year > last_year:
            break
        k += 1
    return out


def name_full_moons(evts):
    fulls = [e for e in evts if e["phase"] == "Full"]
    by_month = {}
    for e in fulls:
        local = to_pacific(e["utc"])
        e["local"] = local
        by_month.setdefault((local.year, local.month), []).append(e)
        e["name"] = MONTH_NAMES[local.month]
    for group in by_month.values():
        if len(group) == 2:
            group[1]["name"] = "Blue"
    # Harvest: the full moon closest to the September equinox; Hunter's next.
    for year in sorted({e["local"].year for e in fulls}):
        eq = september_equinox(year)
        harvest = min(fulls, key=lambda e: abs((e["utc"] - eq).total_seconds()))
        if harvest["local"].year != year:
            continue
        i = fulls.index(harvest)
        harvest["name"] = "Harvest"
        if i + 1 < len(fulls):
            fulls[i + 1]["name"] = "Hunter's"
    # Each new moon takes the name of the following full moon.
    pending = None
    for e in reversed(evts):
        if e["phase"] == "Full":
            pending = e["name"]
        else:
            e["name"] = pending


def main():
    first, last = (int(a) for a in sys.argv[1:3])
    evts = events(first, last)
    name_full_moons(evts)
    rows = [e for e in evts if first <= e["utc"].year <= last and e.get("name")]
    doc = {
        "format": 1,
        "about": "New and full moons for the moon phase lamp. Times are UTC. "
                 "Each moon's colour shows while it waxes and on the full moon; "
                 "names with no colour show as white.",
        "colours": COLOURS,
        "events": [{"phase": e["phase"], "name": e["name"], "zodiac": e["zodiac"],
                    "utc": e["utc"].strftime("%Y-%m-%d %H:%M")} for e in rows],
    }
    json.dump(doc, sys.stdout, indent=2, ensure_ascii=False)
    sys.stdout.write("\n")


if __name__ == "__main__":
    main()
