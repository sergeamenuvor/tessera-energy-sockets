#pragma once
// What the plugin knows: the sockets of Home Assistant's Energy dashboard and what each of them used, hour by hour. Free of
// the screen: tests/day_test.cpp tries it on a computer.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

namespace esphome::energy_sockets {

inline constexpr int MOST = 16;    // sockets at most: about as many as one answer of the app carries
inline constexpr int HOURS = 24;

struct Socket {
  char given[52]{};     // the id of its energy statistic as the app gave it, which cuts a text at 48 bytes
  char stat[128]{};     // the whole id
  char power[52]{};     // its power sensor, "" for none
  char name[52]{};
  int8_t parent = -1;   // the socket it hangs behind, -1 for none
  bool named = false;   // the name is Home Assistant's, not made from the id
  uint8_t tried = 0;    // the endings tried on an id that was cut
  float scale = 0;      // what makes watts of its power sensor's number, 0 while its unit is not known
  float watts = NAN;    // now, with all that hangs behind it
};

// What the sockets used in one day, as Home Assistant's statistics have it: with all that hangs behind a socket.
struct Day {
  uint32_t midnight = 0, end = 0;   // when it began and when the next one does, in seconds since 1970
  uint32_t seen = 0;                // when it was last on the glass, in milliseconds
  uint32_t hours_at[MOST]{}, minutes_at[MOST]{};   // when a socket's hours and its last hour came, 0 for not yet
  float kwh[MOST][HOURS];           // NAN where nothing is known

  Day() { clear(0, 0); }
  void clear(uint32_t start, uint32_t next) {
    midnight = start, end = next;
    std::fill(hours_at, hours_at + MOST, 0u), std::fill(minutes_at, minutes_at + MOST, 0u);
    std::fill(&kwh[0][0], &kwh[0][0] + MOST * HOURS, NAN);
  }
  bool complete(int sockets) const { return std::all_of(hours_at, hours_at + sockets, [](uint32_t at) { return at != 0; }); }
};

// The same day in the shares that are shown. A socket with others behind it counts without them, as Home Assistant's own
// list of devices splits it, so the shares add up to what was used.
struct Shares {
  float kwh[MOST][HOURS]{}, hour[HOURS]{}, socket[MOST]{}, all = 0;
  uint8_t order[MOST]{};   // the sockets, the one that used the most first
  int count = 0, busiest = -1;

  void work_out(const Socket *sockets, int n, const Day &day) {
    *this = {};
    count = n;
    for (int h = 0; h < HOURS; ++h) {
      for (int i = 0; i < n; ++i) {
        float own = known(day.kwh[i][h]);
        for (int c = 0; c < n; ++c)
          if (sockets[c].parent == i) own -= known(day.kwh[c][h]);
        kwh[i][h] = std::max(0.0f, own);
        hour[h] += kwh[i][h], socket[i] += kwh[i][h], all += kwh[i][h];
      }
      if (hour[h] > 0.0005f && (busiest < 0 || hour[h] > hour[busiest])) busiest = h;
    }
    for (int i = 0; i < n; ++i) order[i] = i;
    std::stable_sort(order, order + n, [this](uint8_t a, uint8_t b) { return socket[a] > socket[b]; });
  }
  static float known(float v) { return std::isfinite(v) ? std::max(0.0f, v) : 0; }
};

// The watts of a socket without those behind it; NAN when its sensor says nothing.
inline float own_watts(const Socket *sockets, int n, int i) {
  if (!std::isfinite(sockets[i].watts)) return NAN;
  float own = sockets[i].watts;
  for (int c = 0; c < n; ++c)
    if (sockets[c].parent == i && std::isfinite(sockets[c].watts)) own -= sockets[c].watts;
  return std::max(0.0f, own);
}
inline float all_watts(const Socket *sockets, int n) {
  float all = NAN;
  for (int i = 0; i < n; ++i) {
    const float own = own_watts(sockets, n, i);
    if (std::isfinite(own)) all = (std::isfinite(all) ? all : 0) + own;
  }
  return all;
}

// How long a bar of the ring is, and the circle that says so: the largest round number that stands well inside.
struct Scale { float top, mark; };
inline Scale scale_of(float most) {
  const float top = std::max(most, 0.2f);
  for (float ten = 1000; ten > 0.05f; ten /= 10)
    for (float step : {5.0f, 2.0f, 1.0f})
      if (ten * step <= top * 0.93f) return {top, ten * step};
  return {top, 0.1f};
}

// ---- Numbers as they are written ----

inline std::string number(float v, int decimals) {
  char text[24];
  snprintf(text, sizeof(text), "%.*f", decimals, v);
  return text;
}
inline std::string kwh_text(float v) { return v < 0.005f ? "0" : number(v, v < 9.995f ? 2 : v < 99.95f ? 1 : 0); }
struct Reading { std::string value, unit; };
inline Reading power_text(float watts) {
  if (watts < 999.5f) return {number(watts, 0), "W"};
  return {number(watts / 1000, watts < 9995 ? 2 : 1), "kW"};
}
inline std::string mark_text(float kwh) { return number(kwh, kwh < 0.995f ? 1 : 0); }
// A sign goes before the number (€2.71), a word after it (2.71 kr).
inline std::string money_text(float v, const std::string &money) {
  const std::string amount = number(v, 2);
  const bool word = !money.empty() && ((money[0] >= 'A' && money[0] <= 'Z') || (money[0] >= 'a' && money[0] <= 'z'));
  return word ? amount + " " + money : money + amount;
}

// ---- Ids ----

// "sensor.reading_lamp_energy" -> "Reading lamp energy", until Home Assistant says how it is called.
inline std::string name_from(const std::string &id) {
  const size_t from = id.find_first_of(".:");
  std::string out = from == std::string::npos ? id : id.substr(from + 1);
  std::replace(out.begin(), out.end(), '_', ' ');
  if (!out.empty() && out[0] >= 'a' && out[0] <= 'z') out[0] -= 32;
  return out;
}

// The app hands a plugin 48 bytes of a text. An id that long has lost its end, and the ends of energy sensors are few:
// the n-th whole id it can have been, "" after the last.
inline constexpr size_t TEXT_CUT = 48;
inline std::string whole_id(const std::string &cut, int n) {
  static const char *const ENDS[] = {"_this_month_s_consumption", "_today_s_consumption", "_total_consumption", "_energy_consumption",
                                     "_electric_consumption_kwh", "_summation_delivered", "_total_active_energy", "_total_energy",
                                     "_energy_total", "_energy_kwh_main_channel", "_energy_consumed", "_energy"};
  if (cut.size() < TEXT_CUT) return "";
  for (const char *end : ENDS) {
    const std::string whole = end;
    for (size_t have = whole.size() - 1; have >= 2; --have)
      if (cut.compare(cut.size() - have, have, whole, 0, have) == 0) {
        if (n-- == 0) return cut + whole.substr(have);
        break;
      }
  }
  return "";
}

template <size_t N> void keep(char (&into)[N], const char *text) {
  strncpy(into, text ? text : "", N - 1);
  into[N - 1] = 0;
}

}  // namespace esphome::energy_sockets
