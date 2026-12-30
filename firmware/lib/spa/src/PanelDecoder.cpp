#include "PanelDecoder.h"

#include <string.h>

#include "PanelProtocol.h"

namespace {
constexpr uint8_t CONFIRM = 6;         // identical words in a row before one is believed
constexpr uint8_t PRESS_CONFIRM = 5;   // about 0.1 s of button scans
constexpr uint64_t STALE_MS = 2000;
constexpr uint64_t STEADY_MS = 2000;   // the set temperature blinks about once a second
constexpr uint64_t STUCK_MS = 30000;

char glyph(uint16_t word) {
  using namespace panel;
  static const struct { uint16_t seg; char c; } GLYPHS[] = {
      {0, ' '},
      {A | B | C | D | E | F, '0'}, {B | C, '1'},
      {A | B | D | E | G, '2'},     {A | B | C | D | G, '3'},
      {B | C | F | G, '4'},         {A | C | D | F | G, '5'},
      {A | C | D | E | F | G, '6'}, {A | B | C, '7'},
      {A | B | C | D | E | F | G, '8'}, {A | B | C | D | F | G, '9'},
      {A | D | E | F, 'C'},         {B | C | D | E | G, 'D'},
      {A | D | E | F | G, 'E'},     {A | E | F | G, 'F'},
      {A | B | C | E | F, 'N'}};
  for (const auto& g : GLYPHS)
    if (g.seg == (word & SEGMENTS)) return g.c;
  return '?';
}

bool parseTemp(const char* t, float& celsius) {
  int n = 0;
  for (int i = 0; i < 3; i++) {
    if (t[i] == ' ' && i == 0) continue;
    if (t[i] < '0' || t[i] > '9') return false;
    n = n * 10 + (t[i] - '0');
  }
  if (t[3] == 'C') celsius = n;
  else if (t[3] == 'F') celsius = (n - 32) * 5.0f / 9.0f;
  else return false;
  return celsius >= 0 && celsius <= 60;
}
}  // namespace

void PanelDecoder::Button::sample(bool low, uint64_t now) {
  if (!low) {
    run = 0;
    return;
  }
  if (run == 0) since = now;
  if (run < PRESS_CONFIRM) run++;
  if (run == PRESS_CONFIRM) last = now;
}

void PanelDecoder::onWord(uint16_t word, bool panelLow, uint64_t now) {
  if (word == panel::SCAN_POWER) power_.sample(panelLow, now);
  else if (word == panel::SCAN_HEATER) heater_.sample(panelLow, now);
  else if (word & panel::POS_ANY) onDigit(word, now);
  else if (word & panel::LED_MARK) onLed(word, now);
}

void PanelDecoder::onLed(uint16_t word, uint64_t now) {
  if (word & ~panel::LED_VALID) return;  // corrupt
  if (word != ledCandidate_) {
    ledCandidate_ = word;
    ledRun_ = 0;
  }
  if (ledRun_ < CONFIRM) ledRun_++;
  if (ledRun_ == CONFIRM) {
    led_ = word;
    ledMs_ = now;
  }
}

void PanelDecoder::onDigit(uint16_t word, uint64_t now) {
  int pos;
  switch (word & panel::POS_ANY) {
    case panel::POS1: pos = 0; break;
    case panel::POS2: pos = 1; break;
    case panel::POS3: pos = 2; break;
    case panel::POS4: pos = 3; break;
    default: return;  // two positions at once: corrupt
  }
  scanMs_ = now;
  if (pos == 0) nextPos_ = 0;
  if (pos != nextPos_) {
    nextPos_ = 0xFF;  // missed a digit: wait for the next position 1
    return;
  }
  scan_[pos] = glyph(word);
  nextPos_++;
  if (pos != 3) return;

  if (memcmp(scan_, candidate_, 4) != 0) {
    memcpy(candidate_, scan_, 4);
    displayRun_ = 0;
  }
  if (displayRun_ < CONFIRM) displayRun_++;
  if (displayRun_ == CONFIRM) {
    if (shownMs_ == 0 || memcmp(shown_, candidate_, 4) != 0) {
      memcpy(shown_, candidate_, 4);
      shownSince_ = now;
    }
    shownMs_ = now;
  }
}

PanelState PanelDecoder::state(uint64_t now) const {
  PanelState s;
  s.fresh = ledMs_ && now - ledMs_ <= STALE_MS;
  s.powerOn = led_ & panel::LED_POWER;
  s.heaterActive = led_ & (panel::LED_HEATING | panel::LED_HEAT_STANDBY);
  s.beeping = !(led_ & panel::LED_NO_BEEP);

  const bool scanning = scanMs_ && now - scanMs_ <= STALE_MS;
  const bool confirmed = shownMs_ && now - shownMs_ <= STALE_MS;
  if (confirmed) {
    memcpy(s.display, shown_, 4);
    if (shown_[0] == 'E')
      s.fault = (shown_[1] == 'N' && shown_[2] == 'D') ? Fault::End72h : Fault::ECode;
    s.tempValid = now - shownSince_ >= STEADY_MS && parseTemp(shown_, s.tempC);
  }
  s.displayUnreadable = scanning && (!confirmed || memchr(shown_, '?', 4) != nullptr);

  s.panelPowerMs = power_.last;
  s.panelHeaterMs = heater_.last;
  s.panelPowerStuck = power_.run == PRESS_CONFIRM && now - power_.since >= STUCK_MS;
  return s;
}
