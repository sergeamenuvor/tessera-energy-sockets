#pragma once
// A picture the plugin paints itself: a ring of twenty-four bars, each of up to sixteen colours, turned to its hour. LVGL
// would draw a few hundred turned lines for every frame of a swipe; so it is painted once when something changed, and LVGL
// copies it. Places are fractions of a pixel, and a pixel that is covered in part takes its part of each colour, so a
// share of half a pixel still shows as a tint. Where nothing is painted the card shows through.
//
// Free of the screen: tests/day_test.cpp paints one on a computer.
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace esphome::energy_sockets {

struct Rgb { uint8_t r, g, b; };
inline Rgb mix(Rgb a, Rgb b, float part) {
  const auto one = [part](uint8_t x, uint8_t y) { return static_cast<uint8_t>(x * part + y * (1 - part) + 0.5f); };
  return {one(a.r, b.r), one(a.g, b.g), one(a.b, b.b)};
}

struct Piece { float length; Rgb color; };   // of a bar, from its foot on

class Picture {
 public:
  // Two bytes of colour for every pixel (RGB565) and after them one that says how much of the pixel it covers, as LVGL's
  // RGB565A8 has it.
  Picture(uint8_t *data, int width, int height)
      : color_(reinterpret_cast<uint16_t *>(data)), cover_(data + static_cast<size_t>(width) * height * 2), w_(width), h_(height) {}
  static size_t bytes(int width, int height) { return static_cast<size_t>(width) * height * 3; }

  void clear() { std::memset(color_, 0, bytes(w_, h_)); }

  // Takes away what is painted in a disc.
  void hole(float cx, float cy, float r) {
    const float out = r + 0.5f;
    for (int y = low(cy - out); y <= high(cy + out, h_); ++y)
      for (int x = low(cx - out); x <= high(cx + out, w_); ++x) {
        const float dx = x + 0.5f - cx, dy = y + 0.5f - cy, gone = std::clamp(out - std::sqrt(dx * dx + dy * dy), 0.0f, 1.0f);
        uint8_t &c = cover_[static_cast<size_t>(y) * w_ + x];
        c = static_cast<uint8_t>(c * (1 - gone) + 0.5f);
      }
  }
  void disc(float cx, float cy, float r, Rgb c) {
    const float out = r + 0.5f;
    for (int y = low(cy - out); y <= high(cy + out, h_); ++y)
      for (int x = low(cx - out); x <= high(cx + out, w_); ++x) {
        const float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
        put(x, y, c, out - std::sqrt(dx * dx + dy * dy));
      }
  }

  // A part of a ring with round ends, clockwise from the top, `from` and `to` in turns (0 to 1); a whole ring for a turn.
  void arc(float cx, float cy, float r, float width, float from, float to, Rgb c) {
    if (to <= from) return;
    const bool whole = to - from >= 0.9999f;
    const float reach = r + width / 2 + 0.5f, hollow = std::max(0.0f, r - width / 2 - 0.5f), span = to - from;
    const float ax = cx + r * std::sin(from * TURN), ay = cy - r * std::cos(from * TURN);
    const float bx = cx + r * std::sin(to * TURN), by = cy - r * std::cos(to * TURN);
    for (int y = low(cy - reach); y <= high(cy + reach, h_); ++y) {
      const float dy = y + 0.5f - cy, side = reach * reach - dy * dy;
      if (side <= 0) continue;
      const float half = std::sqrt(side), inner = hollow * hollow - dy * dy, gap = inner > 0 ? std::sqrt(inner) : 0;
      const int first = low(cx - half), last = high(cx + half, w_);
      for (int x = first; x <= last; ++x) {
        const float dx = x + 0.5f - cx;
        if (dx > -gap && dx < gap - 1) {   // the hollow of the ring: on to its other side
          x = std::max(x, static_cast<int>(std::floor(cx + gap - 0.5f)) - 1);
          continue;
        }
        float cover = width / 2 + 0.5f - std::fabs(std::sqrt(dx * dx + dy * dy) - r);
        if (cover <= 0) continue;
        if (!whole) {
          float at = std::atan2(dx, -dy) / TURN - from;
          at -= std::floor(at);
          if (at > span) {
            const float px = x + 0.5f, py = y + 0.5f;
            const float ends = std::min((px - ax) * (px - ax) + (py - ay) * (py - ay), (px - bx) * (px - bx) + (py - by) * (py - by));
            cover = width / 2 + 0.5f - std::sqrt(ends);
          }
        }
        put(x, y, c, cover);
      }
    }
  }

  // A bar that stands `foot` away from a point and leads away from it, turned clockwise from straight up (`turn`, 0 to 1), in
  // the colours of its pieces. The corners of its far end are round.
  void bar(float ox, float oy, float turn, float foot, float width, float corner, const Piece *pieces, int count) {
    float length = 0;
    for (int i = 0; i < count; ++i) length += pieces[i].length;
    if (length < 0.05f) return;
    const float ux = std::sin(turn * TURN), uy = -std::cos(turn * TURN), top = foot + length, half = width / 2;
    corner = std::min({corner, half, length});
    float x1 = 1e9f, x2 = -1e9f, y1 = 1e9f, y2 = -1e9f;
    for (float u : {foot, top})
      for (float v : {-half, half}) {
        const float x = ox + u * ux - v * uy, y = oy + u * uy + v * ux;
        x1 = std::min(x1, x), x2 = std::max(x2, x), y1 = std::min(y1, y), y2 = std::max(y2, y);
      }
    for (int y = low(y1 - 1); y <= high(y2 + 1, h_); ++y)
      for (int x = low(x1 - 1); x <= high(x2 + 1, w_); ++x) {
        const float dx = x + 0.5f - ox, dy = y + 0.5f - oy, u = dx * ux + dy * uy, v = std::fabs(dy * ux - dx * uy);
        float cover = std::min({1.0f, u - foot + 0.5f, half + 0.5f - v, top + 0.5f - u});
        if (cover <= 0) continue;
        const float cu = u - (top - corner), cv = v - (half - corner);
        if (cu > 0 && cv > 0) cover = std::min(cover, corner + 0.5f - std::sqrt(cu * cu + cv * cv));
        if (cover > 0) put(x, y, color_at(u - foot, pieces, count), cover);
      }
  }

 private:
  static constexpr float TURN = 6.2831853f;
  static uint16_t packed(Rgb c) { return static_cast<uint16_t>((c.r >> 3) << 11 | (c.g >> 2) << 5 | c.b >> 3); }
  static Rgb unpacked(uint16_t p) {
    return {static_cast<uint8_t>((p >> 11) * 255 / 31), static_cast<uint8_t>((p >> 5 & 63) * 255 / 63), static_cast<uint8_t>((p & 31) * 255 / 31)};
  }

  // The colour of the pixel around `u`: its pieces, by how much of the pixel each takes.
  static Rgb color_at(float u, const Piece *pieces, int count) {
    float r = 0, g = 0, b = 0, sum = 0, at = 0;
    for (int i = 0; i < count; ++i) {
      const float end = at + pieces[i].length, part = std::min(end, u + 0.5f) - std::max(at, u - 0.5f);
      if (part > 0) r += pieces[i].color.r * part, g += pieces[i].color.g * part, b += pieces[i].color.b * part, sum += part;
      at = end;
    }
    if (sum <= 0) return pieces[u < 0 ? 0 : count - 1].color;
    return {static_cast<uint8_t>(r / sum + 0.5f), static_cast<uint8_t>(g / sum + 0.5f), static_cast<uint8_t>(b / sum + 0.5f)};
  }
  // Lays a colour over the pixel, on so much of it.
  void put(int x, int y, Rgb c, float cover) {
    if (cover <= 0) return;
    const size_t at = static_cast<size_t>(y) * w_ + x;
    const float under = cover >= 1 ? 0 : cover_[at] / 255.0f * (1 - cover), all = std::min(1.0f, cover) + under;
    color_[at] = packed(under > 0 ? mix(c, unpacked(color_[at]), std::min(1.0f, cover) / all) : c);
    cover_[at] = static_cast<uint8_t>(all * 255 + 0.5f);
  }
  static int low(float v) { return std::max(0, static_cast<int>(std::floor(v))); }
  static int high(float v, int size) { return std::min(size - 1, static_cast<int>(std::floor(v))); }

  uint16_t *color_;
  uint8_t *cover_;
  int w_, h_;
};

}  // namespace esphome::energy_sockets
