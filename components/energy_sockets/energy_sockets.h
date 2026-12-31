#pragma once
#include <string>
#include "esphome/core/component.h"
#include "esphome/components/smart_display/plugin_api.h"
#include "day.h"

namespace esphome::energy_sockets {

// What a person sets for a tile.
struct Settings {
  float price = NAN;      // of a kWh; NAN: no costs are shown
  std::string money;
};

// The moment a day began on the screen's calendar, and the one before or after it.
uint32_t midnight_of(uint32_t epoch);
inline uint32_t day_beside(uint32_t midnight, int by) { return midnight_of(midnight + 12 * 3600 + by * 86400); }

// The plugin: an ESPHome component and a tessera::Plugin. It asks Home Assistant for the sockets of its Energy dashboard
// and for what each of them used, one question at a time and only while a tile or its card shows them.
class EnergySockets : public Component, public tessera::Plugin {
 public:
  void setup() override;
  float get_setup_priority() const override { return setup_priority::DATA; }
  void on_interval(uint32_t ms) override;
  void on_standby(bool dark) override { dark_ = dark; }
  void on_message(JsonObjectConst message) override;

  enum class State : uint8_t { ASKING, SILENT, EMPTY, READY };
  State state() const;
  const Socket *sockets() const { return sockets_.data(); }
  int count() const { return sockets_.size(); }
  // The day that starts then, as far as it is known. Whoever shows it says so every second, and what is missing is asked for.
  const Day &watch(uint32_t midnight);
  uint32_t revision() const { return revision_; }        // it is another once anything came
  uint32_t hours_revision() const { return hours_; }     // it is another once something came about the hours

  Settings opened;   // the settings of the tile whose card opened last

 private:
  enum class Ask : uint8_t { SOCKETS, NAMES, POWER, HOURS, MINUTES };
  struct Question {
    uint32_t id = 0, at = 0;     // the number of the question, and when it was asked in milliseconds
    Ask what = Ask::SOCKETS;
    uint16_t sockets = 0;        // the sockets it is about, a bit for each
    uint32_t midnight = 0, from = 0;
  };

  void next();
  bool send(Ask what, const JsonDocument &request, uint16_t sockets = 0, uint32_t midnight = 0, uint32_t from = 0);
  void ask_change(const Day &day, int socket, bool minutes);
  bool ask_states(bool names);
  void heard_sockets(JsonObjectConst result);
  void heard_states(const Question &q, JsonObjectConst result);
  void heard_change(const Question &q, JsonObjectConst result);
  void missed();
  Day *day_of(uint32_t midnight);

  tessera::List<Socket> sockets_;
  tessera::List<Day> days_;
  Question asked_;
  uint32_t revision_ = 1, hours_ = 1;
  uint32_t shown_ = 0, rest_ = 0;            // in milliseconds: when a view last showed something, and until when nothing is asked
  uint32_t sockets_at_ = 0, power_at_ = 0;   // in seconds since 1970: when they last came
  uint8_t power_from_ = 0, misses_ = 0;
  bool dark_ = false, live_ = false;
};

}  // namespace esphome::energy_sockets
