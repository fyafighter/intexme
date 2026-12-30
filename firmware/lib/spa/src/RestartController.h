// Decides when to restart the spa. No hardware access: it sees PanelState and asks
// for button presses. Anything it does not understand ends in "press nothing".
#pragma once
#include <stdint.h>

#include "PanelDecoder.h"

struct Limits {
  uint64_t confirmOffMs = 10 * 1000;          // off for this long before it counts
  uint64_t restartDelayMs = 5 * 60 * 1000;    // then wait this long, measured from shut-off
  uint64_t endDelayMs = 30 * 60 * 1000;       // longer rest after the 72-hour limit (END)
  uint64_t armMs = 60 * 1000;                 // on for this long before a shut-off can be restarted
  uint16_t minRunMinutes = 60;                // shutting off again sooner than this locks out
  uint8_t maxRestartsPerDay = 2;
  float maxTempC = 41.0f;                     // 105.8 F. The panel's highest setting is 104 F
  uint64_t settleMs = 15 * 1000;              // between Power and Heater
  uint64_t settleTimeoutMs = 2 * 60 * 1000;
  uint64_t pressTimeoutMs = 5 * 1000;
  uint8_t pressAttempts = 2;
};

enum class Mode : uint8_t {
  NoReading, Running, ConfirmingOff, Holding, Waiting, StartingPower, Settling, StartingHeater, Locked
};
enum class Button : uint8_t { Power, Heater };

// Kept in flash across reboots
struct Saved {
  static constexpr uint8_t MAX_AGES = 8;
  bool enabled = false;
  bool locked = false;
  uint8_t pressesVerified = 0;  // times a panel Power press matched a power change
  uint8_t ageCount = 0;
  uint16_t ageMinutes[MAX_AGES] = {};  // minutes of powered time since each recent restart
  char lockReason[80] = "";
};

class Hooks {
 public:
  virtual ~Hooks() = default;
  virtual void press(Button b) = 0;
  virtual void release() = 0;
  virtual bool save(const Saved& s) = 0;
  virtual void log(const char* text) = 0;
};

class RestartController {
 public:
  static constexpr uint8_t VERIFY_COUNT = 2;

  RestartController(Hooks& hooks, const Saved& saved, const Limits& limits = Limits());
  void tick(uint64_t now, const PanelState& p);

  // Each returns nullptr when done, or the reason it was refused
  const char* setEnabled(bool on);
  const char* clearLockout();
  const char* startTest(uint64_t now);  // run the restart sequence now, with someone watching

  Mode mode() const { return mode_; }
  const char* detail() const { return detail_; }
  const Saved& saved() const { return saved_; }
  bool panelVerified() const { return saved_.pressesVerified >= VERIFY_COUNT; }
  uint64_t restartAt() const { return mode_ == Mode::Waiting ? waitFrom_ + delay_ : 0; }
  bool haveTemp() const { return haveTemp_; }
  float lastTempC() const { return lastTempC_; }

 private:
  bool restarting() const {
    return mode_ == Mode::StartingPower || mode_ == Mode::Settling || mode_ == Mode::StartingHeater;
  }
  void enter(Mode m, uint64_t now, const char* detail);
  void hold(uint64_t now, const char* why) { enter(Mode::Holding, now, why); }
  void lock(uint64_t now, const char* why);
  bool persist();
  void agePast(uint64_t now);
  void trackPanelPresses(uint64_t now, const PanelState& p);
  void trackHeater(uint64_t now, const PanelState& p);
  void decideAfterOff(uint64_t now, const PanelState& p);
  void beginRestart(uint64_t now);
  void pressStep(uint64_t now, const PanelState& p, Button b, const char* failure);
  bool panelTurnedOff(const PanelState& p) const;

  Hooks& hooks_;
  Saved saved_;
  Limits limits_;
  PanelState panel_;

  Mode mode_ = Mode::NoReading;
  char detail_[80] = "Waiting for the panel";
  uint64_t enteredMs_ = 0, ageTickMs_ = 0;
  uint64_t onSince_ = 0, offSince_ = 0;
  bool armed_ = false;

  bool havePower_ = false, lastPower_ = false;
  uint64_t checkPressAt_ = 0, changeMs_ = 0;
  bool changeToOn_ = false;

  bool heaterWanted_ = false, lastHeater_ = false;
  uint64_t heaterSince_ = 0, heaterDropMs_ = 0;

  bool haveTemp_ = false;
  float lastTempC_ = 0;
  uint64_t tempMs_ = 0;

  uint64_t waitFrom_ = 0, delay_ = 0;
  uint8_t attempts_ = 0;
  uint64_t pressedMs_ = 0;
  uint8_t unsavedMinutes_ = 0;
};
