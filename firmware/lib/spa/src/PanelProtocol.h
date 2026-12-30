// SB-H20 panel bus. The pump base sends 16-bit words, most significant bit first,
// inverted on the wire, about 32 words every 21 ms. Values here are after inversion.
// Protocol facts were published by jnsbyr/esp8266-intexsbh20 and
// nalditopr/intex-purespa-28431-sbh20-esphome. This is a separate implementation.
#pragma once
#include <stdint.h>

namespace panel {
// Button scan words. A pressed button answers its own word by pulling DATA low
// while LATCH is high, straight after the word.
constexpr uint16_t SCAN_POWER = 0x0500;
constexpr uint16_t SCAN_HEATER = 0x8100;

// LED word
constexpr uint16_t LED_MARK = 0x4000;
constexpr uint16_t LED_POWER = 0x0001;
constexpr uint16_t LED_HEATING = 0x0080;
constexpr uint16_t LED_HEAT_STANDBY = 0x0200;  // heater enabled, water at temperature
constexpr uint16_t LED_NO_BEEP = 0x0100;
constexpr uint16_t LED_BUBBLE = 0x0400;
constexpr uint16_t LED_FILTER = 0x1000;
constexpr uint16_t LED_VALID = LED_MARK | LED_POWER | LED_HEATING | LED_HEAT_STANDBY |
                               LED_NO_BEEP | LED_BUBBLE | LED_FILTER;

// Display word: one position bit plus segment bits
constexpr uint16_t POS1 = 0x0040, POS2 = 0x0020, POS3 = 0x0800, POS4 = 0x0004;
constexpr uint16_t POS_ANY = POS1 | POS2 | POS3 | POS4;
constexpr uint16_t A = 0x2000, B = 0x1000, C = 0x0200, D = 0x0400, E = 0x0080, F = 0x0008,
                   G = 0x0010;
constexpr uint16_t SEGMENTS = A | B | C | D | E | F | G;
}  // namespace panel
