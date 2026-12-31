// g++ -std=c++20 -O2 -Wall -I../components/energy_sockets day_test.cpp -o /tmp/day_test && /tmp/day_test
#include <cassert>
#include <chrono>
#include <iostream>
#include <vector>
#include "day.h"
#include "picture.h"
using namespace esphome::energy_sockets;

static bool near(float a, float b) { return std::fabs(a - b) < 1e-4f; }

int main(int argc, char **argv) {
  Socket s[4];
  s[1].parent = 0, s[2].parent = 1;         // a strip, a socket behind it, one behind that
  Day day;
  day.clear(1000, 87400);
  for (int i = 0; i < 4; ++i) day.kwh[i][10] = std::vector<float>{1.0f, 0.6f, 0.1f, 0.3f}[i];
  day.kwh[0][11] = 0.1f, day.kwh[1][11] = 0.2f;   // more behind it than it counted itself: never below nothing
  Shares w;
  w.work_out(s, 4, day);
  assert(near(w.kwh[0][10], 0.4f) && near(w.kwh[1][10], 0.5f) && near(w.kwh[2][10], 0.1f) && near(w.kwh[3][10], 0.3f));
  assert(near(w.hour[10], 1.3f) && near(w.kwh[0][11], 0) && near(w.hour[11], 0.2f) && w.busiest == 10);
  assert(near(w.all, 1.5f) && w.order[0] == 1 && w.order[1] == 0 && w.order[2] == 3 && w.order[3] == 2);
  Day none;
  w.work_out(s, 4, none);
  assert(w.busiest == -1 && w.all == 0 && w.order[0] == 0 && !none.complete(4));

  s[0].watts = 100, s[1].watts = 60, s[2].watts = NAN, s[3].watts = 5;
  assert(near(own_watts(s, 4, 0), 40) && std::isnan(own_watts(s, 4, 2)) && near(all_watts(s, 4), 105));
  for (auto &one : s) one.watts = NAN;
  assert(std::isnan(all_watts(s, 4)));

  assert(near(scale_of(1.42f).mark, 1) && near(scale_of(1.0f).mark, 0.5f) && near(scale_of(0.25f).mark, 0.2f) && near(scale_of(0.02f).top, 0.2f) && near(scale_of(0.02f).mark, 0.1f) && near(scale_of(27).mark, 20));
  for (float m = 0.01f; m < 3000; m *= 1.07f) { const Scale c = scale_of(m); assert(c.mark < c.top && c.mark > c.top * 0.36f); }

  assert(kwh_text(0.004f) == "0" && kwh_text(5.824f) == "5.82" && kwh_text(12.44f) == "12.4" && kwh_text(9.997f) == "10.0" && kwh_text(130.4f) == "130");
  assert(power_text(243.2f).value == "243" && power_text(999.6f).value == "1.00" && power_text(999.6f).unit == "kW" && power_text(12340).value == "12.3");
  assert(money_text(2.709f, "€") == "€2.71" && money_text(2.709f, "kr") == "2.71 kr" && money_text(1, "CHF") == "1.00 CHF" && mark_text(0.5f) == "0.5" && mark_text(1) == "1");
  assert(name_from("sensor.reading_lamp_energy") == "Reading lamp energy");

  // An id the app cut at 48 bytes gets its end back.
  const std::string whole = "sensor.washing_machine_in_the_cellar_this_month_s_consumption", cut = whole.substr(0, 48);
  assert(whole_id(cut, 0) == whole);
  assert(whole_id("sensor.short_energy", 0).empty());
  const std::string second = "sensor.the_heater_under_the_window_in_the_hall_energy";
  bool found = false;
  for (int n = 0; n < 12; ++n) found |= whole_id(second.substr(0, 48), n) == second;
  assert(found);

  // The ring of a day, to look at: a picture on the way out when a file is named.
  const int d = 380;
  std::vector<uint32_t> room((Picture::bytes(d, d) + 3) / 4);
  auto *data = reinterpret_cast<uint8_t *>(room.data());
  Picture p(data, d, d);
  const auto start = std::chrono::steady_clock::now();
  p.clear();
  p.arc(190, 190, 158, 1, 0, 1, {36, 50, 67});
  for (int h = 0; h < 24; ++h) {
    const Piece pieces[] = {{h * 2.0f, {151, 187, 245}}, {6, {156, 107, 78}}, {2.5f, {244, 189, 74}}, {1.2f, {164, 99, 242}}, {0.6f, {66, 105, 208}}, {2, {255, 114, 92}}};
    p.bar(190, 190, (h + 0.5f - 12) / 24, 100, 15.4f, 4, pieces, 6);
  }
  p.arc(190, 190, 89, 3, 0, 1, {36, 50, 67});
  p.arc(190, 190, 89, 3, 0.5f, 1.44f, {127, 143, 161});
  p.hole(190 + 89 * std::sin(1.44f * 6.2831853f), 190 - 89 * std::cos(1.44f * 6.2831853f), 7);
  p.disc(190 + 89 * std::sin(1.44f * 6.2831853f), 190 - 89 * std::cos(1.44f * 6.2831853f), 5, {255, 255, 255});
  const auto us = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - start).count();
  assert(data[2 * d * d] == 0 && data[2 * d * d + 190 * d + 190] == 0);   // the corner and the middle show the card
  if (argc > 1) {
    FILE *f = fopen(argv[1], "wb");
    fprintf(f, "P6 %d %d 255\n", d, d);
    const auto *px = reinterpret_cast<const uint16_t *>(data);
    for (int i = 0; i < d * d; ++i) {   // on the ground of the card
      const int v = px[i], a = data[2 * d * d + i];
      const int c[3] = {(v >> 11) * 255 / 31, (v >> 5 & 63) * 255 / 63, (v & 31) * 255 / 31}, g[3] = {11, 17, 25};
      for (int k = 0; k < 3; ++k) fputc((c[k] * a + g[k] * (255 - a)) / 255, f);
    }
    fclose(f);
  }
  std::cout << "all right, ring painted in " << us << " us\n";
}
