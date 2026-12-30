// Turns raw bus words into a confirmed panel state. No hardware access.
#pragma once
#include <stdint.h>

enum class Fault : uint8_t { None, End72h, ECode };

struct PanelState {
  bool fresh = false;       // LED state confirmed recently. If false, trust nothing below
  bool powerOn = false;
  bool heaterActive = false;  // heating, or enabled and at temperature
  bool beeping = false;
  bool displayUnreadable = false;
  Fault fault = Fault::None;  // what the display shows right now
  char display[5] = "    ";
  bool tempValid = false;     // steady (not blinking) temperature on the display now
  float tempC = 0;
  // Last time the factory panel's own button was seen pressed. 0 = never.
  uint64_t panelPowerMs = 0;
  uint64_t panelHeaterMs = 0;
  bool panelPowerStuck = false;  // reads as pressed for 30 s: the reading is not usable
};

class PanelDecoder {
 public:
  // panelLow: DATA was seen low in the reply window after this word
  void onWord(uint16_t word, bool panelLow, uint64_t now);
  PanelState state(uint64_t now) const;

 private:
  struct Button {
    uint8_t run = 0;
    uint64_t since = 0, last = 0;
    void sample(bool low, uint64_t now);
  };
  void onLed(uint16_t word, uint64_t now);
  void onDigit(uint16_t word, uint64_t now);

  uint16_t ledCandidate_ = 0, led_ = 0;
  uint8_t ledRun_ = 0;
  uint64_t ledMs_ = 0;

  char scan_[5] = "    ", candidate_[5] = "    ", shown_[5] = "    ";
  uint8_t nextPos_ = 0, displayRun_ = 0;
  uint64_t scanMs_ = 0, shownMs_ = 0, shownSince_ = 0;

  Button power_, heater_;
};
