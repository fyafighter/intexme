// Reads the panel bus and presses buttons, on interrupts. ESP32 only.
#pragma once
#include <stdint.h>

namespace panelbus {
struct Word {
  uint16_t value;
  bool panelLow;  // the factory panel answered this button scan
};
struct Stats {
  uint32_t clocks, words, badFrames, dropped;
};

bool begin();             // call from the core that should take the interrupts
bool read(Word& out);     // next word, false if none
void press(uint16_t scanWord);  // hold one button for up to about 0.5 s
void release();
Stats stats();
}  // namespace panelbus
