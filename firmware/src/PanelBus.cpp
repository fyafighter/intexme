#include "PanelBus.h"

#include <Arduino.h>
#include <driver/gpio.h>
#include <esp_intr_alloc.h>
#include <soc/gpio_struct.h>
#include <xtensa/hal.h>

#include "PanelProtocol.h"
#include "config.h"

static_assert(PIN_CLK < 32 && PIN_DATA < 32 && PIN_LATCH < 32, "pins must be below GPIO32");

namespace {
constexpr uint32_t CLK = 1u << PIN_CLK;
constexpr uint32_t DATA = 1u << PIN_DATA;
constexpr uint32_t LATCH = 1u << PIN_LATCH;

constexpr uint32_t CYCLES_PER_US = 240;
constexpr uint32_t LATCH_RISE_LIMIT = 3 * CYCLES_PER_US;
constexpr uint32_t WINDOW_LIMIT = 12 * CYCLES_PER_US;  // LATCH is high for about 8 us
constexpr uint32_t LOW_CYCLES = CYCLES_PER_US;         // a real press lasts about 2 us
constexpr uint8_t PRESS_SCANS = 23;                    // about 0.5 s at one scan per 21 ms

constexpr uint32_t RING = 256;  // power of two
volatile uint32_t ring[RING];
volatile uint32_t head = 0, tail = 0;
volatile uint16_t pressWord = 0;
volatile uint8_t pressLeft = 0;
volatile uint32_t nClocks = 0, nWords = 0, nBad = 0, nDropped = 0;

uint32_t shift = 0;
uint32_t bits = 0;

// Runs from RAM so that saving settings to flash cannot delay it. It drives DATA
// low only right after the exact scan word of the requested button, only while
// LATCH is high, and never for longer than WINDOW_LIMIT.
void IRAM_ATTR onClock(void*) {
  const uint32_t in = GPIO.in;
  const uint32_t status = GPIO.status;
  GPIO.status_w1tc = status;
  if (!(status & CLK)) return;
  nClocks = nClocks + 1;

  if ((in & LATCH) && bits != 15) {  // not inside a word
    if (bits) nBad = nBad + 1;
    bits = 0;
    return;
  }
  shift = (shift << 1) | ((in & DATA) ? 0 : 1);
  if (++bits < 16) return;
  bits = 0;
  const uint16_t word = shift & 0xFFFF;

  // LATCH must rise here, or this was not the end of a real word.
  uint32_t t0 = xthal_get_ccount();
  while (!(GPIO.in & LATCH)) {
    if (xthal_get_ccount() - t0 > LATCH_RISE_LIMIT) {
      nBad = nBad + 1;
      return;
    }
  }
  nWords = nWords + 1;

  bool panelLow = false;
  if (pressLeft && word == pressWord) {
    pressLeft = pressLeft - 1;
    GPIO.out_w1tc = DATA;
    t0 = xthal_get_ccount();
    while ((GPIO.in & LATCH) && xthal_get_ccount() - t0 < WINDOW_LIMIT) {
    }
    GPIO.out_w1ts = DATA;  // open drain: this lets go, it never drives high
  } else if (word == panel::SCAN_POWER || word == panel::SCAN_HEATER) {
    // Did someone press the button on the factory panel?
    t0 = xthal_get_ccount();
    uint32_t lowSince = 0;
    bool low = false;
    for (;;) {
      const uint32_t now = xthal_get_ccount();
      const uint32_t v = GPIO.in;
      if (!(v & LATCH) || now - t0 >= WINDOW_LIMIT) break;
      if (v & DATA) {
        low = false;
      } else if (!low) {
        low = true;
        lowSince = now;
      } else if (now - lowSince >= LOW_CYCLES) {
        panelLow = true;
      }
    }
  }

  const uint32_t next = (head + 1) & (RING - 1);
  if (next == tail) {
    nDropped = nDropped + 1;
    return;
  }
  ring[head] = word | (panelLow ? 0x10000u : 0);
  head = next;
}
}  // namespace

bool panelbus::begin() {
  if (getCpuFrequencyMhz() != CYCLES_PER_US) return false;
  // Level first, so that DATA is released from the moment it becomes an output.
  gpio_set_level(gpio_num_t(PIN_DATA), 1);
  gpio_config_t cfg = {};
  cfg.pin_bit_mask = DATA;
  cfg.mode = GPIO_MODE_INPUT_OUTPUT_OD;
  if (gpio_config(&cfg) != ESP_OK) return false;
  cfg.pin_bit_mask = LATCH;
  cfg.mode = GPIO_MODE_INPUT;
  if (gpio_config(&cfg) != ESP_OK) return false;
  if (gpio_isr_register(onClock, nullptr, ESP_INTR_FLAG_IRAM | ESP_INTR_FLAG_LEVEL3, nullptr) !=
      ESP_OK)
    return false;
  cfg.pin_bit_mask = CLK;
  cfg.intr_type = GPIO_INTR_POSEDGE;
  return gpio_config(&cfg) == ESP_OK;
}

bool panelbus::read(Word& out) {
  if (tail == head) return false;
  const uint32_t v = ring[tail];
  tail = (tail + 1) & (RING - 1);
  out = {uint16_t(v), (v & 0x10000u) != 0};
  return true;
}

void panelbus::press(uint16_t scanWord) {
  pressLeft = 0;
  pressWord = scanWord;
  pressLeft = PRESS_SCANS;
}

void panelbus::release() { pressLeft = 0; }

panelbus::Stats panelbus::stats() { return {nClocks, nWords, nBad, nDropped}; }
