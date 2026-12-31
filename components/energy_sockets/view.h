#pragma once
// What is seen. The day of the sockets as a ring: twenty-four bars around a clock with noon at its top and midnight at its
// foot, each as long as what was used in that hour and in the colours of the sockets that used it, the same colours Home
// Assistant gives them. Beside it the list of the sockets, which says whose colour is whose. A tap on a socket or on an
// hour shows that one alone. One View draws the tile at every size and the card a smaller tile opens.
#include "energy_sockets.h"
#include "picture.h"

namespace esphome::energy_sockets {

using tessera::Font;
namespace ui = tessera::ui;

struct Box {
  int x = 0, y = 0, w = 0, h = 0;
  bool holds(tessera::Point p, int slack = 0) const {
    return w > 0 && p.x >= x - slack && p.y >= y - slack && p.x < x + w + slack && p.y < y + h + slack;
  }
};
inline Rgb rgb(lv_color_t c) { return {c.red, c.green, c.blue}; }
inline Rgb role(theme::Role r) { return rgb(ui::color(r)); }
inline void show(lv_obj_t *o, bool on) {
  if (o && lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN) == on) on ? lv_obj_remove_flag(o, LV_OBJ_FLAG_HIDDEN) : lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
}
inline lv_obj_t *plain(lv_obj_t *parent, const Box &at, lv_event_cb_t draw, void *self) {
  lv_obj_t *o = lv_obj_create(parent);
  lv_obj_remove_style_all(o);
  lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_pos(o, at.x, at.y);
  lv_obj_set_size(o, at.w, at.h);
  lv_obj_add_event_cb(o, draw, LV_EVENT_DRAW_MAIN, self);
  return o;
}

// The ground everything stands on, which paints the dots, lines and bars of the list itself: one object for all of them.
class Board {
 public:
  void make(lv_obj_t *parent, int w, int h) { obj_ = plain(parent, {0, 0, w, h}, draw, this); }
  lv_obj_t *obj() const { return obj_; }
  void begin() { next_.clear(); }
  void add(int x, int y, int w, int h, Rgb c) { next_.push_back({static_cast<int16_t>(x), static_cast<int16_t>(y), static_cast<int16_t>(w), static_cast<int16_t>(h), c.r, c.g, c.b, 0}); }
  void end() {
    if (next_.size() == shapes_.size() && (next_.empty() || !memcmp(next_.data(), shapes_.data(), next_.size() * sizeof(Shape)))) return;
    shapes_.swap(next_);
    lv_obj_invalidate(obj_);
  }

 private:
  struct Shape { int16_t x, y, w, h; uint8_t r, g, b, spare; };
  static void draw(lv_event_t *e) {
    const auto *self = static_cast<const Board *>(lv_event_get_user_data(e));
    lv_area_t a;
    lv_obj_get_coords(self->obj_, &a);
    for (const Shape &s : self->shapes_) {
      lv_draw_rect_dsc_t d;
      lv_draw_rect_dsc_init(&d);
      d.radius = LV_RADIUS_CIRCLE;
      d.bg_color = lv_color_make(s.r, s.g, s.b);
      const lv_area_t at{a.x1 + s.x, a.y1 + s.y, a.x1 + s.x + s.w - 1, a.y1 + s.y + s.h - 1};
      lv_draw_rect(lv_event_get_layer(e), &d, &at);
    }
  }
  lv_obj_t *obj_{};
  tessera::List<Shape> shapes_, next_;
};

// The object that shows the picture of the ring, or of the row of bars on a low tile.
class Drawing {
 public:
  void make(lv_obj_t *parent, const Box &at) {
    at_ = at;
    obj_ = plain(parent, at, draw, this);
  }
  lv_obj_t *obj() const { return obj_; }
  const Box &at() const { return at_; }
  Picture paint() {
    if (pixels_.empty()) {
      pixels_.resize((Picture::bytes(at_.w, at_.h) + 3) / 4);   // in words, so every pixel lies as it must
      image_.header.magic = LV_IMAGE_HEADER_MAGIC;
      image_.header.cf = LV_COLOR_FORMAT_RGB565A8;
      image_.header.w = at_.w, image_.header.h = at_.h;
      image_.header.stride = at_.w * 2;
      image_.data_size = Picture::bytes(at_.w, at_.h);
      image_.data = reinterpret_cast<const uint8_t *>(pixels_.data());
    }
    lv_obj_invalidate(obj_);
    Picture picture(reinterpret_cast<uint8_t *>(pixels_.data()), at_.w, at_.h);
    picture.clear();
    return picture;
  }

 private:
  static void draw(lv_event_t *e) {
    const auto *self = static_cast<const Drawing *>(lv_event_get_user_data(e));
    if (self->pixels_.empty()) return;
    lv_draw_image_dsc_t d;
    lv_draw_image_dsc_init(&d);
    d.src = &self->image_;
    lv_area_t a;
    lv_obj_get_coords(self->obj_, &a);
    lv_draw_image(lv_event_get_layer(e), &d, &a);
  }
  Box at_;
  lv_obj_t *obj_{};
  tessera::List<uint32_t> pixels_;
  lv_image_dsc_t image_{};
};

class View {
 public:
  explicit View(EnergySockets *plugin) : plugin_(plugin) {}
  View(const View &) = delete;

  // How the room is used. LINE: a number, and the hours as a row of bars where there is width for them. RING: the ring
  // alone. WIDE and TALL: the ring and a short list beside or under it. PAGE: all of it, with the keys to other days; on a
  // screen that stands the ring is on top.
  enum class Form : uint8_t { LINE, RING, WIDE, TALL, PAGE };
  static Form form_of(int w, int h) {
    if (h < ui::mm(24)) return Form::LINE;
    if ((w >= ui::mm(96) && h >= ui::mm(46)) || (w >= ui::mm(60) && h >= ui::mm(96))) return Form::PAGE;
    if (w * 10 >= h * 16) return Form::WIDE;
    if (h * 100 >= w * 135 || (w >= ui::mm(60) && h >= ui::mm(46))) return Form::TALL;
    return Form::RING;
  }

  void create(lv_obj_t *room, int w, int h, const Settings &settings) {
    W_ = w, H_ = h, settings_ = settings, form_ = form_of(w, h);
    key_ = ui::mm(7), gap_ = ui::mm(4);
    board_.make(room, w, h);
    lv_obj_t *root = board_.obj();
    if (form_ == Form::PAGE) make_page(root);
    else if (form_ == Form::WIDE) make_wide(root);
    else if (form_ == Form::TALL) make_tall(root);
    else if (form_ == Form::RING) make_ring(root, {(w - std::min(w, h)) / 2, (h - std::min(w, h)) / 2, std::min(w, h), std::min(w, h)});
    else make_line(root);
    note_ = ui::text(root, Font::BODY_LARGE, theme::INSTRUMENT_INK);
    lv_obj_set_style_text_align(note_, LV_TEXT_ALIGN_CENTER, 0);
    show(note_, false);
  }

  bool page() const { return form_ == Form::PAGE; }

  // Once a second, with the clock.
  void tick(uint32_t epoch) {
    if (!epoch) return;
    now_ = epoch;
    const uint32_t today = midnight_of(epoch);
    if (today != today_) {
      if (day_ == today_) day_ = today;
      today_ = today, stale_ = true;
    }
    // Back to today by itself: a tile on the wall is read by whoever walks past next.
    if (touched_ && millis() - touched_ > 90000) home();
    const Day &day = plugin_->watch(day_);
    const uint32_t revision = plugin_->revision(), hours = plugin_->hours_revision(), slot = epoch / 240;
    if (!stale_ && revision == revision_ && slot == slot_) return;
    const bool redraw = stale_ || hours != hours_ || slot != slot_;
    revision_ = revision, hours_ = hours, slot_ = slot, stale_ = false;
    paint(day, redraw);
  }
  void again() {
    stale_ = true;
    tick(now_);
  }

  // Whether a tap here is on a key that takes one after the other.
  bool steps(tessera::Point at) const { return back_.at.holds(at, slack()) || on_.at.holds(at, slack()) || more_.at.holds(at, slack()); }
  // A tap on the page: true when it was for something.
  bool tap(tessera::Point at) {
    if (form_ != Form::PAGE || !now_) return false;
    touched_ = std::max<uint32_t>(1, millis());
    if (back_.at.holds(at, slack())) return go(-1);
    if (on_.at.holds(at, slack())) return day_ < today_ ? go(1) : false;
    if (more_.at.holds(at, slack())) {
      ++page_;
      again();
      return true;
    }
    for (const Row &r : rows_)
      if (r.socket >= 0 && r.at.holds(at)) {
        pick_ = pick_ == r.socket ? -1 : r.socket, hour_ = -1;
        again();
        return true;
      }
    const Box &d = dial_.at();
    if (d.holds(at)) {
      const float dx = at.x - d.x - d.w / 2.0f, dy = at.y - d.y - d.h / 2.0f;
      int hour = static_cast<int>(std::floor(std::atan2(dx, -dy) / 6.2831853f * HOURS + HOURS / 2)) % HOURS;
      // The middle, and an hour with nothing in it, show everything again.
      if (std::sqrt(dx * dx + dy * dy) < shape_.path - ui::mm(1) || shares_.hour[hour] <= 0) hour = -1;
      hour_ = hour == hour_ ? -1 : hour, pick_ = -1;
      again();
      return true;
    }
    if (Box{panel_.x, panel_.y, panel_.w, key_}.holds(at)) {   // the words of the day
      home();
      again();
      return true;
    }
    return false;
  }

 private:
  struct Key { lv_obj_t *box{}, *face{}; Box at; };
  struct Figure { lv_obj_t *value{}, *unit{}, *word{}; int x = 0, base = 0, w = 0; };
  struct Row { lv_obj_t *name{}, *watts{}, *value{}, *unit{}; Box at; int socket = -1; };
  // The measures of the ring: where its bars stand and how wide, the circle of the clock inside them, its middle's words.
  struct Shape { float radius = 0, foot = 0, width = 0, corner = 0, path = 0, line = 0, dot = 0, tick = 0; bool large = false; };

  int slack() const { return ui::px(4); }
  bool go(int by) {
    const uint32_t next = day_beside(day_, by);
    if (next > today_ || today_ - next > 1100u * 86400) return false;
    day_ = next, pick_ = hour_ = -1;
    again();
    return true;
  }
  void home() { touched_ = 0, day_ = today_, pick_ = hour_ = -1, page_ = 0, stale_ = true; }

  // ---- Making the parts ----

  static int ascent(Font f) { const lv_font_t *face = ui::font(f); return face ? lv_font_get_line_height(face) - face->base_line : 0; }
  static int digits(Font f) {   // how high its digits are
    lv_font_glyph_dsc_t g{};
    const lv_font_t *face = ui::font(f);
    return face && lv_font_get_glyph_dsc(face, &g, '0', 0) ? g.box_h : ui::line_height(f) * 6 / 10;
  }
  // Places a label by the line its letters stand on; `x` is the left end of its room.
  static void put(lv_obj_t *label, Font f, int x, int base, int w) {
    lv_obj_set_pos(label, x, base - ascent(f));
    lv_obj_set_size(label, std::max(1, w), ui::line_height(f) + ui::px(3));
  }
  static lv_obj_t *word(lv_obj_t *parent, Font f, theme::Role r, lv_text_align_t align = LV_TEXT_ALIGN_LEFT) {
    lv_obj_t *l = ui::label(parent, f, r);
    lv_obj_set_style_text_align(l, align, 0);
    return l;
  }
  Key make_key(lv_obj_t *root, Font f) {
    Key k;
    k.box = ui::block(root, theme::INSTRUMENT_LINE);
    ui::takes_taps(k.box);
    lv_obj_set_style_radius(k.box, LV_RADIUS_CIRCLE, 0);
    k.face = word(k.box, f, theme::INSTRUMENT_INK, LV_TEXT_ALIGN_CENTER);
    return k;
  }
  void put_key(Key &k, Font f, const Box &at) {
    k.at = at;
    lv_obj_set_pos(k.box, at.x, at.y);
    lv_obj_set_size(k.box, at.w, at.h);
    lv_obj_set_size(k.face, at.w, ui::line_height(f) + ui::px(2));
    lv_obj_set_pos(k.face, 0, (at.h - ui::line_height(f)) / 2);
  }
  Figure make_figure(lv_obj_t *root, int x, int base, int w) {
    Figure f;
    f.value = word(root, Font::VALUE, theme::INSTRUMENT_INK);
    f.unit = word(root, Font::BODY_LARGE, theme::INSTRUMENT_MUTED);
    f.word = word(root, Font::BODY, theme::INSTRUMENT_MUTED);
    f.x = x, f.base = base, f.w = w;
    return f;
  }

  void make_ring(lv_obj_t *root, const Box &at) {
    dial_.make(root, at);
    const float r = at.w / 2.0f;
    shape_.large = at.w >= ui::mm(48);
    shape_.radius = r - 0.5f;
    shape_.foot = r * (shape_.large ? 0.53f : 0.555f);
    shape_.width = r * 0.082f, shape_.corner = shape_.large ? ui::px(5) : ui::px(3);
    shape_.path = shape_.foot - r * (shape_.large ? 0.056f : 0.085f);
    shape_.line = shape_.large ? ui::px(4) : ui::px(3), shape_.dot = r * (shape_.large ? 0.027f : 0.042f);
    shape_.tick = std::max(1.2f, r * 0.011f);
    middle_ = word(dial_.obj(), Font::VALUE, theme::INSTRUMENT_INK, LV_TEXT_ALIGN_CENTER);
    middle_word_ = word(dial_.obj(), shape_.large ? Font::BODY_LARGE : Font::BODY, theme::INSTRUMENT_MUTED, LV_TEXT_ALIGN_CENTER);
    if (!shape_.large) return;
    for (auto &l : clock_) l = word(dial_.obj(), Font::BODY, theme::INSTRUMENT_MUTED, LV_TEXT_ALIGN_CENTER);
    mark_ = word(dial_.obj(), Font::BODY, theme::INSTRUMENT_MUTED, LV_TEXT_ALIGN_CENTER);
  }

  void make_page(lv_obj_t *root) {
    const bool stands = H_ > W_;
    const int d = stands ? std::min(W_, H_ * 47 / 100) : std::min(H_, W_ - ui::mm(50) - gap_);
    make_ring(root, stands ? Box{(W_ - d) / 2, 0, d, d} : Box{0, (H_ - d) / 2, d, d});
    panel_ = stands ? Box{0, d + ui::mm(3), W_, H_ - d - ui::mm(3)} : Box{d + gap_, 0, W_ - d - gap_, H_};
    const bool roomy = panel_.h >= ui::mm(60);
    title_ = word(root, Font::HEADLINE, theme::INSTRUMENT_INK);
    date_ = word(root, Font::BODY, theme::INSTRUMENT_MUTED);
    back_ = make_key(root, Font::ICON_SMALL), on_ = make_key(root, Font::ICON_SMALL), more_ = make_key(root, Font::BODY);
    ui::set_text(back_.face, ui::icon(0xF0141)), ui::set_text(on_.face, ui::icon(0xF0142));
    put_key(on_, Font::ICON_SMALL, {W_ - key_, panel_.y, key_, key_});
    put_key(back_, Font::ICON_SMALL, {W_ - 2 * key_ - ui::px(8), panel_.y, key_, key_});
    const int base = panel_.y + key_ + ui::px(roomy ? 22 : 12) + digits(Font::VALUE), under = base + ui::px(roomy ? 24 : 21);
    // Three figures where they have the room, else two.
    const bool three = panel_.w >= ui::mm(60);
    const int second = panel_.w * (three ? 46 : 54) / 100, third = panel_.w * 76 / 100;
    figures_.push_back(make_figure(root, panel_.x, base, second - ui::px(8)));
    figures_.push_back(make_figure(root, panel_.x + second, base, (three ? third : panel_.w) - second - (three ? ui::px(8) : 0)));
    if (three) figures_.push_back(make_figure(root, panel_.x + third, base, panel_.w - third));
    word_drop_ = under - base;
    line_y_ = under + ui::px(roomy ? 17 : 11);
    make_rows(root, {panel_.x, line_y_ + ui::px(roomy ? 13 : 9), panel_.w, H_ - line_y_ - ui::px(roomy ? 13 : 9)});
  }

  void make_wide(lv_obj_t *root) {
    make_ring(root, {0, 0, H_, H_});
    panel_ = {H_ + gap_, 0, W_ - H_ - gap_, H_};
    const int base = ui::px(6) + digits(Font::VALUE);
    word_drop_ = ui::px(24);
    figures_.push_back(make_figure(root, panel_.x, base, panel_.w));
    const int y = base + word_drop_ + ui::px(14);
    make_rows(root, {panel_.x, y, panel_.w, H_ - y});
  }

  void make_tall(lv_obj_t *root) {
    if (W_ < ui::mm(60)) {
      const int d = std::min(W_, H_ - ui::mm(14));
      make_ring(root, {(W_ - d) / 2, 0, d, d});
      make_rows(root, {0, d + ui::mm(2), W_, H_ - d - ui::mm(2)});
      return;
    }
    const int d = std::min(H_ / 2, W_ - ui::mm(28) - gap_), x = d + gap_;
    make_ring(root, {0, 0, d, d});
    word_drop_ = ui::px(24);
    const int one = digits(Font::VALUE) + word_drop_, base = (d - 2 * one - ui::mm(4)) / 2 + digits(Font::VALUE);
    figures_.push_back(make_figure(root, x, base, W_ - x));
    figures_.push_back(make_figure(root, x, base + one + ui::mm(4), W_ - x));
    make_rows(root, {0, d + ui::mm(3), W_, H_ - d - ui::mm(3)});
  }

  void make_line(lv_obj_t *root) {
    word_drop_ = ui::px(24);
    const bool strip = W_ >= ui::mm(56);
    const int left = strip ? std::max(ui::mm(27), W_ * 30 / 100) : W_;
    figures_.push_back(make_figure(root, 0, (H_ - digits(Font::VALUE) - word_drop_) / 2 + digits(Font::VALUE), left));
    if (strip) strip_.make(root, {left + gap_ / 2, 0, W_ - left - gap_ / 2, H_});
  }

  static int thin() { return ui::line_height(Font::BODY) + ui::px(5); }
  static int bar() { return std::max(2, ui::px(4)); }
  static int full() { return ui::line_height(Font::BODY) + ui::px(3) + bar() + ui::px(4); }
  int most_columns() const { return rows_at_.w >= 2 * ui::mm(31) + gap_ ? 2 : 1; }
  void make_rows(lv_obj_t *root, const Box &at) {
    rows_at_ = at;
    const int places = std::min(MOST, std::max(0, at.h / thin()) * most_columns());
    for (int i = 0; i < places; ++i)
      rows_.push_back({word(root, Font::BODY, theme::INSTRUMENT_INK), word(root, Font::BODY, theme::INSTRUMENT_MUTED, LV_TEXT_ALIGN_RIGHT),
                       word(root, Font::TITLE, theme::INSTRUMENT_INK, LV_TEXT_ALIGN_RIGHT), word(root, Font::BODY, theme::INSTRUMENT_MUTED)});
  }

  // ---- Showing the day ----

  static Rgb color_of(int socket) {
    const Rgb c = role(static_cast<theme::Role>(theme::CHART_1 + socket % 9));
    return socket < 9 ? c : mix(c, role(theme::INSTRUMENT_INK), 0.55f);
  }
  const char *text(const char *key) const { return plugin_->text(key); }
  // "11:00", or "11 AM" where the screen writes its hours that way.
  static std::string clock(uint32_t epoch) {
    std::string t = tessera::clock_text(epoch);
    const size_t whole = t.find(":00 ");
    if (whole != std::string::npos) t.erase(whole, 3);
    return t;
  }
  std::string day_word() const {
    if (day_ == today_) return text("today");
    return day_ == day_beside(today_, -1) ? text("yesterday") : tessera::date_text(day_ + 12 * 3600);
  }

  void paint(const Day &day, bool redraw) {
    const auto state = plugin_->state();
    const bool ready = state == EnergySockets::State::READY, waits = state == EnergySockets::State::ASKING;
    const Socket *sockets = plugin_->sockets();
    const int n = ready ? plugin_->count() : 0;
    if (pick_ >= n) pick_ = -1;
    shares_.work_out(sockets, n, day);
    if (hour_ >= 0 && shares_.hour[hour_] <= 0) hour_ = -1;
    const bool whole = ready && day.complete(n), live = day_ == today_ && hour_ < 0;
    const float used = hour_ >= 0 ? shares_.hour[hour_] : pick_ >= 0 ? shares_.socket[pick_] : shares_.all;
    const float watts = !live || !n ? NAN : pick_ >= 0 ? own_watts(sockets, n, pick_) : all_watts(sockets, n);

    paint_note(state);
    const bool face = ready || waits;
    if (dial_.obj()) {
      show(dial_.obj(), face);
      if (face) paint_middle(whole, used, watts);
      if (face && redraw) paint_ring();
    }
    if (strip_.obj()) {
      show(strip_.obj(), ready);
      if (ready && redraw) paint_strip();
    }
    paint_figures(face, whole, used, watts);
    if (form_ == Form::PAGE) paint_title(face);
    board_.begin();
    if (form_ == Form::PAGE && face) board_.add(panel_.x, line_y_, panel_.w, 1, role(theme::INSTRUMENT_LINE));
    paint_rows(sockets, n, live);
    board_.end();
  }

  void paint_note(EnergySockets::State state) {
    const bool on = state == EnergySockets::State::EMPTY || state == EnergySockets::State::SILENT;
    show(note_, on);
    if (!on) return;
    ui::set_color(note_, theme::INSTRUMENT_INK);
    ui::set_font(note_, W_ >= ui::mm(60) && H_ >= ui::mm(24) ? Font::BODY_LARGE : Font::BODY);
    ui::set_text(note_, text(state == EnergySockets::State::SILENT ? "silent" : H_ >= ui::mm(24) ? "empty" : "empty_short"));
    const int w = std::min(W_, ui::mm(90));
    lv_obj_set_size(note_, w, LV_SIZE_CONTENT);
    lv_obj_update_layout(note_);
    const int h = std::min(H_, static_cast<int>(lv_obj_get_height(note_)));
    lv_obj_set_size(note_, w, h);
    lv_obj_set_pos(note_, (W_ - w) / 2, (H_ - h) / 2);
  }

  void paint_middle(bool whole, float used, float watts) {
    const bool power = std::isfinite(watts) && form_ != Form::RING && !(form_ == Form::TALL && figures_.empty());
    std::string value = whole ? kwh_text(used) : "", unit = "kWh";
    if (power) {
      const Reading r = power_text(watts);
      value = r.value, unit = tessera::fill(text("now"), "unit", r.unit);
    }
    if (value.empty()) value = "-", unit = "";
    const int d = dial_.at().w;
    const float inside = shape_.path - shape_.line;
    const int side = shape_.large ? ui::text_width("18", Font::BODY) + ui::px(14) : static_cast<int>(inside * 0.2f), room = static_cast<int>(2 * (inside - side));
    Font font = Font::HEADLINE;
    for (Font f : {Font::DIGITS, Font::VALUE})
      if ((shape_.large || f != Font::DIGITS) && ui::covers(value, f) && ui::text_width(value, f) <= room) {
        font = f;
        break;
      }
    const Font below = shape_.large ? Font::BODY_LARGE : Font::BODY;
    const int base = d / 2 - ui::px(5) + digits(font) / 2, w = ui::text_width(value, font) + 2, ww = ui::text_width(unit, below) + 2;
    ui::set_font(middle_, font);
    ui::set_text(middle_, value), ui::set_text(middle_word_, unit);
    ui::set_color(middle_, theme::INSTRUMENT_INK), ui::set_color(middle_word_, theme::INSTRUMENT_MUTED);
    put(middle_, font, (d - w) / 2, base, w);
    put(middle_word_, below, (d - ww) / 2, base + ui::px(font == Font::DIGITS ? 28 : shape_.large ? 25 : 21), ww);
  }

  void paint_ring() {
    const int d = dial_.at().w;
    const float c = d / 2.0f, room = shape_.radius - shape_.foot;
    const Rgb line = role(theme::INSTRUMENT_LINE), quiet = role(theme::INSTRUMENT_MUTED);
    const Scale scale = scale_of(*std::max_element(shares_.hour, shares_.hour + HOURS));
    const auto length = [&](int h) { return shares_.hour[h] * room / scale.top; };
    Picture p = dial_.paint();

    if (mark_) show(mark_, shares_.busiest >= 0);
    if (mark_ && shares_.busiest >= 0) {
      // The circle that says how long a bar is. Its number stands at the foot, between the bars around midnight, or at the
      // side where those reach it.
      const float r = shape_.foot + room * scale.mark / scale.top;
      ui::set_text(mark_, mark_text(scale.mark) + " kWh");
      ui::set_color(mark_, theme::INSTRUMENT_MUTED);
      const int w = ui::text_width(mark_text(scale.mark) + " kWh", Font::BODY) + ui::px(8), h = ui::line_height(Font::BODY);
      const bool foot = std::max(length(23), length(0)) < r - shape_.foot - h * 0.8f;
      const float gap = (foot ? w : h) / 2.0f / r / 6.2831853f, at = foot ? 0.5f : 0.75f;
      p.arc(c, c, r, 1, at + gap, at + 1 - gap, line);
      const int x = std::max(0, static_cast<int>(foot ? c - w / 2.0f : c - r - w / 2.0f));
      const int base = static_cast<int>(foot ? std::min<float>(c + r, d - h / 2.0f) : c) + digits(Font::BODY) / 2;
      put(mark_, Font::BODY, x, base, w);
    }

    const int running = day_ == today_ ? tessera::local_time(now_).hour : HOURS - 1;
    for (int h = 0; h < HOURS; ++h) {
      const float turn = (h + 0.5f - HOURS / 2) / HOURS;
      if (length(h) < 0.6f) {
        const float a = turn * 6.2831853f, r = shape_.foot + shape_.tick * 2;
        p.disc(c + r * std::sin(a), c - r * std::cos(a), shape_.tick, h < running ? mix(quiet, line, 0.5f) : line);
        continue;
      }
      Piece pieces[MOST];
      const int count = pieces_of(h, room / scale.top, pieces);
      p.bar(c, c, turn, shape_.foot, shape_.width, shape_.corner, pieces, count);
    }

    // The clock: the day so far, and where it is now.
    p.arc(c, c, shape_.path, shape_.line, 0, 1, line);
    float at = 1;
    if (day_ == today_) {
      const auto t = tessera::local_time(now_);
      at = (t.hour * 60 + t.minute) / 1440.0f;
    }
    p.arc(c, c, shape_.path, shape_.line, 0.5f, 0.5f + at, quiet);
    if (at < 1) {
      const float a = (0.5f + at) * 6.2831853f, x = c + shape_.path * std::sin(a), y = c - shape_.path * std::cos(a);
      p.hole(x, y, shape_.dot + ui::px(3));
      p.disc(x, y, shape_.dot, role(theme::INSTRUMENT_INK));
    }
    if (clock_[0]) {
      const bool twelve = tessera::clock_text(now_).find('M') != std::string::npos;
      static const char *const DAY[] = {"12", "18", "0", "6"}, *const HALF[] = {"12 PM", "6", "12 AM", "6"};
      const int high = digits(Font::BODY);
      const float r = shape_.path - shape_.line - ui::px(6);
      for (int i = 0; i < 4; ++i) {
        const std::string t = (twelve ? HALF : DAY)[i];
        const int w = ui::text_width(t, Font::BODY) + 2;
        const float side = r - w / 2.0f, up = r - high / 2.0f;
        const float x = i == 1 ? c + side : i == 3 ? c - side : c, y = i == 0 ? c - up : i == 2 ? c + up : c;
        ui::set_text(clock_[i], t);
        ui::set_color(clock_[i], theme::INSTRUMENT_MUTED);
        put(clock_[i], Font::BODY, static_cast<int>(x - w / 2.0f), static_cast<int>(y + high / 2.0f), w);
      }
    }
  }

  // The colours of one hour, the socket that used most today at the foot. What is not chosen steps back.
  int pieces_of(int h, float per_kwh, Piece (&out)[MOST]) const {
    int count = 0;
    const Rgb ground = role(theme::INSTRUMENT), line = role(theme::INSTRUMENT_LINE);
    if (pick_ >= 0) {
      const float own = shares_.kwh[pick_][h], rest = shares_.hour[h] - own;
      if (own > 0) out[count++] = {own * per_kwh, color_of(pick_)};
      if (rest > 0) out[count++] = {rest * per_kwh, line};
      return count;
    }
    for (int k = 0; k < shares_.count; ++k) {
      const int i = shares_.order[k];
      if (shares_.kwh[i][h] <= 0) continue;
      const Rgb c = color_of(i);
      out[count++] = {shares_.kwh[i][h] * per_kwh, hour_ >= 0 && hour_ != h ? mix(c, ground, 0.3f) : c};
    }
    return count;
  }

  void paint_strip() {
    const Box &at = strip_.at();
    const Rgb line = role(theme::INSTRUMENT_LINE);
    const float top = std::max(0.2f, *std::max_element(shares_.hour, shares_.hour + HOURS)), step = static_cast<float>(at.w) / HOURS;
    Picture p = strip_.paint();
    for (int h = 0; h < HOURS; ++h) {
      const float x = (h + 0.5f) * step, width = std::max(2.0f, step * 0.62f);
      if (shares_.hour[h] * at.h / top < 0.6f) {
        p.disc(x, at.h - 2, 1.4f, line);
        continue;
      }
      Piece pieces[MOST];
      p.bar(x, at.h, 0, 0, width, ui::px(3), pieces, pieces_of(h, (at.h - 1) / top, pieces));
    }
  }

  void paint_title(bool on) {
    for (lv_obj_t *o : {title_, date_, back_.box, on_.box}) show(o, on);
    if (!on) return;
    std::string title = day_word(), beside = day_ == today_ || day_ == day_beside(today_, -1) ? tessera::date_text(day_ + 12 * 3600) : "";
    if (hour_ >= 0) {
      beside = title;
      title = tessera::fill(tessera::fill(text("hours"), "from", clock(day_ + hour_ * 3600)).c_str(), "to", clock(day_ + hour_ * 3600 + 3600));
    }
    const int room = back_.at.x - panel_.x - ui::px(8), base = panel_.y + key_ / 2 + digits(Font::HEADLINE) / 2;
    const int w = std::min(room, ui::text_width(title, Font::HEADLINE) + 2), rest = room - w - ui::px(10);
    const bool fits = !beside.empty() && ui::text_width(beside, Font::BODY) + 2 <= rest;
    ui::set_text(title_, title), ui::set_text(date_, beside);
    ui::set_color(title_, theme::INSTRUMENT_INK), ui::set_color(date_, theme::INSTRUMENT_MUTED);
    put(title_, Font::HEADLINE, panel_.x, base, w);
    put(date_, Font::BODY, panel_.x + w + ui::px(10), base, rest);
    show(date_, fits);
    const bool later = day_ < today_;
    for (Key *k : {&back_, &on_}) {
      const bool can = k == &back_ || later;
      lv_obj_set_style_bg_color(k->box, ui::color(theme::INSTRUMENT_LINE), 0);
      lv_obj_set_style_bg_opa(k->box, can ? LV_OPA_80 : LV_OPA_40, 0);
      lv_obj_set_style_text_opa(k->face, can ? LV_OPA_COVER : LV_OPA_40, 0);
      ui::set_color(k->face, theme::INSTRUMENT_INK);
    }
  }

  void set_figure(Figure &f, const std::string &value, const std::string &unit, const std::string &below) {
    for (lv_obj_t *o : {f.value, f.unit, f.word}) show(o, !value.empty());
    if (value.empty()) return;
    const int space = ui::px(5), wide = unit.empty() ? 0 : ui::text_width(unit, Font::BODY_LARGE) + 2 + space;
    const Font font = ui::text_width(value, Font::VALUE) + 2 + wide <= f.w ? Font::VALUE : Font::HEADLINE;
    const int w = std::min(ui::text_width(value, font) + 2, f.w);
    ui::set_font(f.value, font);
    ui::set_text(f.value, value), ui::set_text(f.unit, unit), ui::set_text(f.word, below);
    ui::set_color(f.value, theme::INSTRUMENT_INK), ui::set_color(f.unit, theme::INSTRUMENT_MUTED), ui::set_color(f.word, theme::INSTRUMENT_MUTED);
    put(f.value, font, f.x, f.base, w);
    put(f.unit, Font::BODY_LARGE, f.x + w + space - 2, f.base, std::max(1, wide));
    put(f.word, Font::BODY, f.x, f.base + word_drop_, f.w);
  }
  void paint_figures(bool face, bool whole, float used, float watts) {
    if (figures_.empty()) return;
    const bool priced = std::isfinite(settings_.price);
    const std::string kwh = !face ? "" : whole ? kwh_text(used) : "-", cost = priced && whole ? money_text(used * settings_.price, settings_.money) : "";
    if (form_ == Form::PAGE) {
      set_figure(figures_[0], kwh, "kWh", pick_ >= 0 ? plugin_->sockets()[pick_].name : text("all"));
      size_t next = 1;
      if (!cost.empty()) set_figure(figures_[next++], cost, "", text("cost"));
      if (next < figures_.size()) {
        if (!whole || shares_.busiest < 0) set_figure(figures_[next++], "", "", "");
        else if (pick_ >= 0) set_figure(figures_[next++], number(shares_.all > 0 ? used / shares_.all * 100 : 0, 0), "%", text("of_all"));
        else if (hour_ >= 0) set_figure(figures_[next++], number(used / shares_.all * 100, 0), "%", text("of_day"));
        else set_figure(figures_[next++], clock(day_ + shares_.busiest * 3600), "", text("busiest"));
      }
      while (next < figures_.size()) set_figure(figures_[next++], "", "", "");
      return;
    }
    std::string below = text("today");
    if (!cost.empty()) below = tessera::fill(text("today_cost"), "cost", cost);
    else if (form_ == Form::LINE && std::isfinite(watts)) {
      const Reading r = power_text(watts);
      below = r.value + " " + tessera::fill(text("now"), "unit", r.unit);
    }
    set_figure(figures_[0], kwh, "kWh", below);
    if (figures_.size() > 1) set_figure(figures_[1], whole && shares_.busiest >= 0 ? clock(day_ + shares_.busiest * 3600) : "", "", text("busiest"));
  }

  void paint_rows(const Socket *sockets, int n, bool live) {
    const Box &r = rows_at_;
    int shown = n, columns = 1, height = r.h, first = 0;
    const auto fit = [&](int pitch) { return pitch > 0 ? height / pitch : 0; };
    const auto lay = [&]() { columns = fit(full()) >= shown || (fit(full()) * most_columns() < shown && fit(thin()) >= shown) ? 1 : most_columns(); };
    int places = static_cast<int>(rows_.size());
    if (n > places && form_ == Form::PAGE) {   // more than fit: a key turns to the rest
      height -= key_ + ui::px(6);
      places = std::max(1, std::min<int>(rows_.size(), fit(thin()) * most_columns()));
      const int pages = (n + places - 1) / places;
      page_ %= pages;
      first = page_ * places;
      put_key(more_, Font::BODY, {r.x, r.y + r.h - key_, r.w, key_});
      ui::set_text(more_.face, std::string(text("more")) + " " + std::to_string(page_ + 1) + "/" + std::to_string(pages));
      ui::set_color(more_.face, theme::INSTRUMENT_INK);
      lv_obj_set_style_bg_color(more_.box, ui::color(theme::INSTRUMENT_LINE), 0);
      shown = std::min(places, n - first);
    } else {
      more_.at = {};
      shown = std::min(n, places);
    }
    show(more_.box, more_.at.w > 0);
    lay();
    const int lines = shown ? (std::max(shown, n > places ? places : 0) + columns - 1) / columns : 1;
    const int pitch = std::min(height / std::max(1, lines), ui::mm(8)), between = columns > 1 ? gap_ : 0, w = (r.w - between) / columns;
    const bool bars = pitch >= full(), units = w >= ui::mm(38), powers = live && w >= ui::mm(45);
    const Font name_font = bars && pitch >= ui::line_height(Font::BODY_LARGE) + bar() + ui::px(13) && w >= ui::mm(56) ? Font::BODY_LARGE : Font::BODY;
    const int dot = ui::px(12), inset = dot + ui::px(10), unit_w = units ? ui::text_width("kWh", Font::BODY) + 1 + ui::px(4) : 0;
    const int value_w = ui::text_width("88.88", Font::TITLE) + 2, watts_w = ui::text_width("8.88 kW", Font::BODY) + 2;
    float most = 0;
    for (int i = 0; i < n; ++i) most = std::max(most, amount(i));
    const Rgb ground = role(theme::INSTRUMENT), track = mix(role(theme::INSTRUMENT_LINE), ground, 0.7f);
    for (size_t k = 0; k < rows_.size(); ++k) {
      Row &row = rows_[k];
      const bool on = static_cast<int>(k) < shown;
      for (lv_obj_t *o : {row.name, row.value}) show(o, on);
      show(row.watts, on && powers), show(row.unit, on && units);
      row.socket = on ? shares_.order[first + k] : -1;
      if (!on) continue;
      const int i = row.socket, x = r.x + static_cast<int>(k) / lines * (w + between), y = r.y + static_cast<int>(k) % lines * pitch;
      const float used = amount(i), own = powers ? own_watts(sockets, n, i) : NAN;
      const bool dim = pick_ >= 0 && pick_ != i;
      row.at = {x, y, w, pitch};
      const int text_h = ui::line_height(name_font), block = bars ? text_h + ui::px(3) + bar() : text_h;
      const int top = y + (pitch - block) / 2, base = top + ascent(name_font);
      const Rgb c = dim ? mix(color_of(i), ground, 0.4f) : color_of(i);
      std::string name = sockets[i].name;
      if (has_behind(sockets, n, i)) name = tessera::fill(text("rest"), "name", name);
      const int right = x + w - unit_w, value_x = right - value_w, name_right = powers ? value_x - ui::px(8) - watts_w : value_x - ui::px(6);
      ui::set_font(row.name, name_font);
      ui::set_text(row.name, name), ui::set_text(row.value, kwh_text(used));
      if (units) ui::set_text(row.unit, "kWh");
      if (powers) {
        const Reading p = std::isfinite(own) ? power_text(own) : Reading{};
        ui::set_text(row.watts, p.value.empty() ? "" : p.value + " " + p.unit);
        put(row.watts, Font::BODY, value_x - ui::px(8) - watts_w, base, watts_w);
        ui::set_color(row.watts, theme::INSTRUMENT_MUTED);
      }
      ui::set_color(row.name, dim ? theme::INSTRUMENT_MUTED : theme::INSTRUMENT_INK);
      ui::set_color(row.value, dim ? theme::INSTRUMENT_MUTED : theme::INSTRUMENT_INK);
      ui::set_color(row.unit, theme::INSTRUMENT_MUTED);
      put(row.name, name_font, x + inset, base, name_right - x - inset);
      put(row.value, Font::TITLE, value_x, base, value_w);
      put(row.unit, Font::BODY, right + ui::px(4), base, unit_w - ui::px(4));
      board_.add(x, base - digits(name_font) / 2 - dot / 2, dot, dot, c);
      if (!bars) continue;
      const int bx = x + inset, bw = w - inset, by = top + text_h + ui::px(3);
      board_.add(bx, by, bw, bar(), track);
      if (used > 0.0005f && most > 0) board_.add(bx, by, std::max<int>(bar(), lroundf(bw * used / most)), bar(), c);
    }
  }
  float amount(int i) const { return hour_ >= 0 ? shares_.kwh[i][hour_] : shares_.socket[i]; }
  static bool has_behind(const Socket *s, int n, int i) {
    return std::any_of(s, s + n, [i](const Socket &one) { return one.parent == i; });
  }

  EnergySockets *plugin_;
  Settings settings_;
  int W_ = 0, H_ = 0, key_ = 0, gap_ = 0, word_drop_ = 0, line_y_ = 0;
  Form form_ = Form::LINE;
  Box panel_, rows_at_;
  Board board_;
  Drawing dial_, strip_;
  Shape shape_;
  lv_obj_t *note_{}, *title_{}, *date_{}, *middle_{}, *middle_word_{}, *mark_{}, *clock_[4]{};
  Key back_, on_, more_;
  tessera::List<Figure> figures_;
  tessera::List<Row> rows_;
  Shares shares_;

  uint32_t now_ = 0, today_ = 0, day_ = 0;             // seconds since 1970; the day that shows
  uint32_t touched_ = 0;                                // when a finger last did something here, in milliseconds
  uint32_t revision_ = 0, hours_ = 0, slot_ = 0;
  int pick_ = -1, hour_ = -1, page_ = 0;                // the socket or the hour that shows alone
  bool stale_ = true;
};

class DayTile : public tessera::Tile {
 public:
  explicit DayTile(EnergySockets *plugin) : plugin_(plugin), view_(plugin) {}
  void create(const tessera::TileContext &c) override {
    tile_ = c.tile;
    settings_.price = c.options["price"] | NAN;
    settings_.money = c.options["money"] | "\u20ac";
    dress();
    view_.create(c.parent, c.width, c.height, settings_);
  }
  void on_state(JsonObjectConst) override {}
  void on_tick(uint32_t epoch) override {
    dress();
    view_.tick(epoch);
  }
  void on_theme() override {
    dress();
    view_.again();
  }
  bool tap_repeats() override { return view_.page() && view_.steps(tessera::tap_point()); }
  void on_tap() override {
    if (view_.page()) {
      view_.tap(tessera::tap_point());
      return;
    }
    plugin_->opened = settings_;
    tessera::open_card(plugin_->plugin_id(), "day", "", tile_, plugin_->text("title"));
  }

 private:
  static void dress() { ui::set_card_color(tessera::CardColor::INSTRUMENT); }
  EnergySockets *plugin_;
  Settings settings_;
  View view_;
  int tile_ = -1;
};

// The page a smaller tile opens.
class DayCard : public tessera::Card {
 public:
  explicit DayCard(EnergySockets *plugin) : plugin_(plugin), view_(plugin) {}
  void open(const tessera::CardContext &c) override {
    margin_ = ui::mm(2);
    ground_ = ui::block(c.parent, theme::INSTRUMENT);
    lv_obj_set_pos(ground_, margin_, 0);
    lv_obj_set_size(ground_, c.width - 2 * margin_, c.height - margin_);
    lv_obj_set_style_radius(ground_, ui::px(22), 0);
    inset_ = ui::mm(2);
    lv_obj_t *room = ui::block(ground_, theme::INSTRUMENT);
    lv_obj_set_style_bg_opa(room, LV_OPA_TRANSP, 0);
    lv_obj_set_style_radius(room, 0, 0);
    lv_obj_set_pos(room, inset_, inset_);
    const int w = c.width - 2 * (margin_ + inset_), h = c.height - margin_ - 2 * inset_;
    lv_obj_set_size(room, w, h);
    view_.create(room, w, h, plugin_->opened);
  }
  void on_state(JsonObjectConst) override {}
  void on_tick(uint32_t epoch) override { view_.tick(epoch); }
  void on_theme() override {
    lv_obj_set_style_bg_color(ground_, ui::color(theme::INSTRUMENT), 0);
    view_.again();
  }
  bool tap_repeats() override { return view_.steps(point()); }
  void on_tap() override { view_.tap(point()); }

 private:
  tessera::Point point() const {
    tessera::Point p = tessera::tap_point();
    p.x -= margin_ + inset_, p.y -= inset_;
    return p;
  }
  EnergySockets *plugin_;
  View view_;
  lv_obj_t *ground_{};
  int margin_ = 0, inset_ = 0;
};

}  // namespace esphome::energy_sockets
