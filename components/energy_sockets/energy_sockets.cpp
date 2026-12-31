#include "energy_sockets.h"
#include <ctime>
#include "esphome/core/hal.h"
#include "view.h"

namespace esphome::energy_sockets {

namespace {

constexpr uint32_t PATIENCE = 15000, REST = 10000, SHOWN = 3000;   // milliseconds
constexpr uint32_t LATE = 25;             // Home Assistant writes its statistics ten seconds after every fifth minute
constexpr uint32_t POWER_EVERY = 20, SOCKETS_EVERY = 1800, EMPTY_EVERY = 60;   // seconds
constexpr size_t REQUEST = 500, KEY = 32;   // the most bytes of a question; the app cuts the names in an answer at 32

std::string utc(uint32_t epoch) {
  const time_t at = epoch;
  tm parts{};
  gmtime_r(&at, &parts);
  char text[24];
  strftime(text, sizeof(text), "%Y-%m-%dT%H:%M:%SZ", &parts);
  return text;
}

// "Fridge Energy" is the energy sensor of the socket "Fridge": a socket without a name of its own is called that.
std::string without_kind(std::string name) {
  static const char *const KINDS[] = {" this month's consumption", " today's consumption", " total consumption", " energy consumption",
                                      " total energy", " energy total", " energy", " summation delivered"};
  std::string low = name;
  for (char &c : low)
    if (c >= 'A' && c <= 'Z') c += 32;
  for (const char *kind : KINDS) {
    const size_t length = strlen(kind);
    if (low.size() > length && low.compare(low.size() - length, length, kind) == 0) return name.substr(0, name.size() - length);
  }
  return name;
}

float scale_of_unit(const char *unit) {
  if (!strcmp(unit, "kW")) return 1000;
  if (!strcmp(unit, "MW")) return 1000000;
  if (!strcmp(unit, "mW")) return 0.001f;
  return 1;
}

}  // namespace

uint32_t midnight_of(uint32_t epoch) {
  const auto now = tessera::local_time(epoch);
  uint32_t at = epoch - (now.hour * 3600u + now.minute * 60u + now.second);
  // On the day the clock changes the way back is an hour longer or shorter than the clock says.
  const auto then = tessera::local_time(at);
  if (then.hour >= 12) at += (24 - then.hour) * 3600u - then.minute * 60u;
  else at -= then.hour * 3600u + then.minute * 60u;
  return at;
}

void EnergySockets::setup() {
  add_tile("day", [this]() { return new DayTile(this); });
  add_card("day", [this]() { return new DayCard(this); }, true);
}

EnergySockets::State EnergySockets::state() const {
  if (!sockets_at_) return misses_ >= 3 ? State::SILENT : State::ASKING;
  return sockets_.empty() ? State::EMPTY : State::READY;
}

Day *EnergySockets::day_of(uint32_t midnight) {
  for (Day &d : days_)
    if (d.midnight == midnight) return &d;
  return nullptr;
}

const Day &EnergySockets::watch(uint32_t midnight) {
  constexpr size_t KEPT = 4;
  shown_ = millis();
  Day *day = day_of(midnight);
  if (!day) {
    if (days_.capacity() < KEPT) days_.reserve(KEPT);
    if (days_.size() < KEPT) days_.emplace_back(), day = &days_.back();
    else day = &*std::min_element(days_.begin(), days_.end(), [](const Day &a, const Day &b) { return a.seen < b.seen; });
    day->clear(midnight, day_beside(midnight, 1));
  }
  day->seen = shown_;
  return *day;
}

void EnergySockets::on_interval(uint32_t ms) {
  if (asked_.id && millis() - asked_.at < PATIENCE) return;
  if (asked_.id) missed();
  next();
}

// No answer, or none that says anything: a moment of rest, so a Home Assistant that starts is not asked without end.
void EnergySockets::missed() {
  asked_.id = 0;
  rest_ = millis() + REST;
  if (misses_ < 255) ++misses_;
  ++revision_;
}

// The next thing that is missing, one at a time.
void EnergySockets::next() {
  const uint32_t ms = millis(), now = tessera::epoch();
  if (asked_.id || !now || dark_ || !shown_ || ms - shown_ > SHOWN || (rest_ && static_cast<int32_t>(rest_ - ms) > 0)) return;
  rest_ = 0;
  if (!sockets_at_ || now - sockets_at_ >= (sockets_.empty() ? EMPTY_EVERY : SOCKETS_EVERY)) {
    JsonDocument request;
    request["ask"] = "energy/get_prefs";
    send(Ask::SOCKETS, request);
    return;
  }
  if (ask_states(true)) return;
  // What is on the glass now comes first, and of a day its whole hours before the one that runs.
  const auto shows = [&](const Day &d) { return d.midnight && ms - d.seen <= SHOWN; };
  const auto today = [&](const Day &d) { return now >= d.midnight && now < d.end; };
  live_ = std::any_of(days_.begin(), days_.end(), [&](const Day &d) { return shows(d) && today(d); });
  if (live_ && (power_from_ || !power_at_ || now - power_at_ >= POWER_EVERY) && ask_states(false)) return;
  const auto stale = [&](uint32_t at, uint32_t every) { return (now - LATE) / every != (at - LATE) / every; };
  for (const Day &d : days_) {
    if (!shows(d)) continue;
    const int hour = today(d) ? tessera::local_time(now).hour : HOURS;
    for (int i = 0; i < count(); ++i) {
      const uint32_t at = d.hours_at[i];
      bool due = !at || (at < d.end + LATE && stale(at, 3600));
      // The hour that just ended can be a few minutes late.
      if (!due && hour > 0 && hour < HOURS && at > d.midnight && stale(at, 300) && tessera::local_time(now).minute < 12) due = true;
      if (due) return ask_change(d, i, false);
    }
    if (hour < HOURS)
      for (int i = 0; i < count(); ++i)
        if (!d.minutes_at[i] || stale(d.minutes_at[i], 300)) return ask_change(d, i, true);
  }
}

bool EnergySockets::send(Ask what, const JsonDocument &request, uint16_t sockets, uint32_t midnight, uint32_t from) {
  asked_.id = tessera::send(this, request.as<JsonObjectConst>());
  asked_.at = millis(), asked_.what = what, asked_.sockets = sockets, asked_.midnight = midnight, asked_.from = from;
  if (!asked_.id) missed();
  return asked_.id != 0;
}

// What one socket used in every hour of a day, or in every five minutes of the hour that runs.
void EnergySockets::ask_change(const Day &day, int socket, bool minutes) {
  const uint32_t now = tessera::epoch();
  const auto t = tessera::local_time(now);
  const uint32_t from = minutes ? now - t.minute * 60u - t.second : day.midnight;
  JsonDocument request;
  request["ask"] = "recorder/statistics_during_period";
  JsonObject data = request["data"].to<JsonObject>();
  data["start_time"] = utc(from);
  data["end_time"] = utc(day.end);
  data["statistic_ids"].to<JsonArray>().add(sockets_[socket].stat);
  data["period"] = minutes ? "5minute" : "hour";
  data["types"].to<JsonArray>().add("change");
  data["units"]["energy"] = "kWh";
  send(minutes ? Ask::MINUTES : Ask::HOURS, request, 1u << socket, day.midnight, from);
}

// What the power sensors say now, or how the sockets without a name of their own are called: as many as one question holds.
bool EnergySockets::ask_states(bool names) {
  const uint32_t now = tessera::epoch();
  JsonDocument request;
  request["ask"] = "history/history_during_period";
  JsonObject data = request["data"].to<JsonObject>();
  data["start_time"] = utc(now - 30);
  data["minimal_response"] = true;
  JsonArray ids = data["entity_ids"].to<JsonArray>();
  uint16_t asked = 0;
  bool units = names;
  int i = names ? 0 : power_from_;
  for (; i < count(); ++i) {
    Socket &s = sockets_[i];
    const char *id = names ? s.stat : s.power;
    if (names && (s.named || !strchr(id, '.') || strchr(id, ':'))) {
      s.named = true;
      continue;
    }
    if (!*id) continue;
    // Two ids that begin alike would be one in the answer: the second waits for the next question.
    bool alike = false;
    for (int k = 0; k < i; ++k) alike |= (asked >> k & 1) && !strncmp(id, names ? sockets_[k].stat : sockets_[k].power, KEY);
    if (alike) break;
    ids.add(id);
    if (measureJson(request) > REQUEST - 24) {   // room for the last word of the question
      ids.remove(ids.size() - 1);
      break;
    }
    asked |= 1u << i;
    units |= !s.scale;
  }
  if (!names) power_from_ = i < count() ? i : 0;
  if (!asked) {
    if (!names) power_at_ = now;
    return false;
  }
  data["no_attributes"] = !units;
  if (!names && !power_from_) power_at_ = now;
  return send(names ? Ask::NAMES : Ask::POWER, request, asked);
}

void EnergySockets::on_message(JsonObjectConst message) {
  if (!asked_.id || (message["re"] | 0u) != asked_.id) return;
  const Question q = asked_;
  if (!(message["ok"] | false)) {
    // A question about one socket that Home Assistant refuses is not asked again and again, so the others get their turn.
    if (q.what == Ask::HOURS || q.what == Ask::MINUTES) heard_change(q, JsonObjectConst());
    if (q.what == Ask::NAMES)
      for (int i = 0; i < count(); ++i) sockets_[i].named |= q.sockets >> i & 1;
    return missed();
  }
  asked_.id = 0;
  misses_ = 0;
  JsonObjectConst result = message["result"];
  if (q.what == Ask::SOCKETS) heard_sockets(result);
  else if (q.what == Ask::HOURS || q.what == Ask::MINUTES) heard_change(q, result);
  else heard_states(q, result);
  ++revision_;
  next();
}

// The devices of the Energy dashboard, in its order, which is also the order of their colours.
void EnergySockets::heard_sockets(JsonObjectConst result) {
  tessera::List<Socket> found;
  tessera::List<std::string> behind;
  for (JsonObjectConst d : result["device_consumption"].as<JsonArrayConst>()) {
    const char *stat = d["stat_consumption"] | "";
    if (!*stat || found.size() == MOST) continue;
    Socket s;
    keep(s.given, stat);
    keep(s.stat, stat);
    keep(s.power, d["stat_rate"] | "");
    const char *name = d["name"] | "";
    s.named = *name;
    keep(s.name, *name ? name : name_from(stat).c_str());
    found.push_back(s);
    behind.push_back(d["included_in_stat"] | "");
  }
  for (size_t i = 0; i < found.size(); ++i)
    for (size_t k = 0; k < found.size(); ++k)
      if (k != i && !behind[i].empty() && behind[i] == found[k].given) found[i].parent = k;
  sockets_at_ = tessera::epoch();
  // What was learned about a socket stays, and with the same sockets in the same places their hours too.
  bool same = found.size() == sockets_.size();
  for (size_t i = 0; i < found.size(); ++i) {
    same &= i < sockets_.size() && !strcmp(found[i].given, sockets_[i].given);
    for (const Socket &old : sockets_)
      if (!strcmp(old.given, found[i].given)) {
        keep(found[i].stat, old.stat);
        found[i].tried = old.tried;
        if (!found[i].named && old.named) keep(found[i].name, old.name), found[i].named = true;
        if (!strcmp(old.power, found[i].power)) found[i].scale = old.scale, found[i].watts = old.watts;
      }
  }
  sockets_ = std::move(found);
  if (!same) {
    for (Day &d : days_) d.clear(d.midnight, d.end);
    power_from_ = 0, power_at_ = 0;
  }
  ++hours_;
}

void EnergySockets::heard_states(const Question &q, JsonObjectConst result) {
  for (int i = 0; i < count(); ++i) {
    if (!(q.sockets >> i & 1)) continue;
    Socket &s = sockets_[i];
    char key[KEY + 1];
    keep(key, q.what == Ask::NAMES ? s.stat : s.power);
    JsonArrayConst rows = result[key];
    if (q.what == Ask::NAMES) {
      const char *name = rows[0]["a"]["friendly_name"] | "";
      if (*name) keep(s.name, without_kind(name).c_str());
      s.named = true;
      continue;
    }
    if (const char *unit = rows[0]["a"]["unit_of_measurement"] | static_cast<const char *>(nullptr)) s.scale = scale_of_unit(unit);
    const char *state = "";
    for (JsonObjectConst row : rows) state = row["s"] | "";
    char *end = nullptr;
    const float number = strtof(state, &end);
    s.watts = *state && end != state && std::isfinite(number) ? std::max(0.0f, number * (s.scale ? s.scale : 1)) : NAN;
  }
}

void EnergySockets::heard_change(const Question &q, JsonObjectConst result) {
  Day *day = day_of(q.midnight);
  int i = 0;
  while (i < count() && !(q.sockets >> i & 1)) ++i;
  if (!day || i >= count()) return;
  const uint32_t now = tessera::epoch();
  float sum[HOURS];
  std::fill(sum, sum + HOURS, NAN);
  JsonArrayConst changes = result["change"];
  auto change = changes.begin();
  bool any = false;
  for (JsonVariantConst start : result["start"].as<JsonArrayConst>()) {
    if (change == changes.end()) break;
    const JsonVariantConst value = *change;
    ++change;
    double at = start.as<double>();
    if (at > 1e11) at /= 1000;   // milliseconds
    any = true;
    if (at < q.from || at >= day->end || !value.is<float>()) continue;
    float &hour = sum[tessera::local_time(static_cast<uint32_t>(at)).hour];
    hour = (std::isfinite(hour) ? hour : 0) + std::max(0.0f, value.as<float>());
  }
  if (q.what == Ask::MINUTES) {
    float &hour = day->kwh[i][tessera::local_time(q.from).hour];
    const float used = sum[tessera::local_time(q.from).hour];
    if (std::isfinite(used) || !std::isfinite(hour)) hour = std::isfinite(used) ? used : 0;
    day->minutes_at[i] = now;
  } else {
    // An id that came without its end has no statistics: the next one it can have been.
    Socket &s = sockets_[i];
    if (!any && strlen(s.given) >= TEXT_CUT && s.tried != 255) {
      const std::string whole = whole_id(s.given, s.tried);
      if (!whole.empty() && whole.size() < sizeof(s.stat)) {
        keep(s.stat, whole.c_str());
        ++s.tried;
        return;
      }
      keep(s.stat, s.given);
      s.tried = 255;
    } else if (any) {
      s.tried = 255;
    }
    for (int h = 0; h < HOURS; ++h)
      if (std::isfinite(sum[h])) day->kwh[i][h] = sum[h];
    day->hours_at[i] = now;
  }
  ++hours_;
}

}  // namespace esphome::energy_sockets
