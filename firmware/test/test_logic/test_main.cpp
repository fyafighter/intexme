// Runs the real decoder and controller against a simulated pump base.
#include <unity.h>

#include <string>
#include <vector>

#include "PanelDecoder.h"
#include "PanelProtocol.h"
#include "RestartController.h"

using namespace panel;

static uint16_t seg(char c) {
  switch (c) {
    case '0': return A | B | C | D | E | F;
    case '1': return B | C;
    case '2': return A | B | D | E | G;
    case '3': return A | B | C | D | G;
    case '4': return B | C | F | G;
    case '5': return A | C | D | F | G;
    case '6': return A | C | D | E | F | G;
    case '7': return A | B | C;
    case '8': return SEGMENTS;
    case '9': return A | B | C | D | F | G;
    case 'C': return A | D | E | F;
    case 'D': return B | C | D | E | G;
    case 'E': return A | D | E | F | G;
    case 'F': return A | E | F | G;
    case 'N': return A | B | C | E | F;
    case '?': return A | D;
    default: return 0;
  }
}

struct Sim : Hooks {
  bool power = false, heater = false, bus = true, deaf = false, saveOk = true, hidePresses = false;
  std::string shows = "100F", offShows = "    ";
  uint64_t now = 1000;
  int powerPresses = 0, heaterPresses = 0;
  uint16_t held = 0;          // by the controller
  uint16_t panelHeld = 0;     // by a person
  uint64_t panelUntil = 0, beepUntil = 0;
  Saved flash;
  std::vector<std::string> logs;
  PanelDecoder decoder;
  RestartController* c = nullptr;

  explicit Sim(Limits l = Limits()) : limits(l) { boot(); }
  ~Sim() override { delete c; }
  Limits limits;
  void boot() {
    delete c;
    decoder = PanelDecoder();
    held = 0;
    c = new RestartController(*this, flash, limits);
  }

  void toggle(uint16_t b) {
    if (b == SCAN_POWER) {
      power = !power;
      heater = false;
    } else if (power) {
      heater = !heater;
    }
    beepUntil = now + 300;
  }
  void press(Button b) override {
    held = b == Button::Power ? SCAN_POWER : SCAN_HEATER;
    (b == Button::Power ? powerPresses : heaterPresses)++;
    if (!deaf) toggle(held);
  }
  void release() override { held = 0; }
  bool save(const Saved& s) override {
    if (saveOk) flash = s;
    return saveOk;
  }
  void log(const char* t) override { logs.push_back(t); }

  void cycle() {
    if (bus) {
      uint16_t led = LED_MARK | (now < beepUntil ? 0 : LED_NO_BEEP) | (power ? LED_POWER : 0) |
                     (heater ? LED_HEATING | LED_FILTER : 0);
      const std::string& d = power ? shows : offShows;
      const uint16_t pos[] = {POS1, POS2, POS3, POS4};
      for (int i = 0; i < 4; i++) decoder.onWord(pos[i] | seg(d[i]), false, now);
      decoder.onWord(led, false, now);
      for (uint16_t b : {SCAN_POWER, SCAN_HEATER})
        decoder.onWord(b, now < panelUntil && panelHeld == b && !hidePresses, now);
    }
    c->tick(now, decoder.state(now));
    now += 21;
  }
  void run(double seconds) {
    for (uint64_t end = now + uint64_t(seconds * 1000); now < end;) cycle();
  }
  void person(uint16_t b) {
    panelHeld = b;
    panelUntil = now + 500;
    run(0.3);
    toggle(b);
    run(2);
  }
  void selfOff() { power = heater = false; }
  // On, heating, panel presses checked, automatic restart on
  void ready() {
    run(1);
    person(SCAN_POWER);
    person(SCAN_POWER);
    person(SCAN_POWER);
    person(SCAN_HEATER);
    TEST_ASSERT_NULL(c->setEnabled(true));
    run(120);
    TEST_ASSERT_TRUE(c->mode() == Mode::Running);
  }
};

#define MODE(s, m) TEST_ASSERT_TRUE_MESSAGE((s).c->mode() == Mode::m, (s).c->detail())
#define NO_PRESS(s) TEST_ASSERT_EQUAL(0, (s).powerPresses + (s).heaterPresses)

void setUp() {}
void tearDown() {}

void restarts_with_heater_after_wait() {
  Sim s;
  s.ready();
  s.selfOff();
  s.run(290);
  MODE(s, Waiting);
  NO_PRESS(s);
  s.run(60);
  MODE(s, Running);
  TEST_ASSERT_TRUE(s.power && s.heater);
  TEST_ASSERT_EQUAL(1, s.powerPresses);
  TEST_ASSERT_EQUAL(1, s.heaterPresses);
  TEST_ASSERT_EQUAL(1, s.flash.ageCount);
}

void heater_stays_off_if_person_turned_it_off() {
  Sim s;
  s.ready();
  s.person(SCAN_HEATER);
  s.run(60);
  s.selfOff();
  s.run(400);
  TEST_ASSERT_TRUE(s.power && !s.heater);
  TEST_ASSERT_EQUAL(0, s.heaterPresses);
}

void heater_returns_if_it_dropped_before_power() {
  Sim s;
  s.ready();
  s.heater = false;
  s.run(30);
  s.selfOff();
  s.run(400);
  TEST_ASSERT_TRUE(s.power && s.heater);
}

void panel_off_is_respected() {
  Sim s;
  s.ready();
  s.person(SCAN_POWER);
  s.run(24 * 3600);
  MODE(s, Holding);
  NO_PRESS(s);
}

void switched_off_never_presses() {
  Sim s;
  s.ready();
  s.c->setEnabled(false);
  s.selfOff();
  s.run(3600);
  NO_PRESS(s);
  s.c->setEnabled(true);  // enabling later must not start a spa that is already off
  s.run(3600);
  NO_PRESS(s);
}

void switching_off_cancels_the_wait() {
  Sim s;
  s.ready();
  s.selfOff();
  s.run(100);
  s.c->setEnabled(false);
  s.run(3600);
  NO_PRESS(s);
}

void cannot_enable_until_presses_are_seen() {
  Sim s;
  s.power = true;
  s.run(120);
  TEST_ASSERT_NOT_NULL(s.c->setEnabled(true));
  TEST_ASSERT_FALSE(s.c->saved().enabled);
}

void missed_panel_press_pauses_restart() {
  Sim s;
  s.ready();
  s.person(SCAN_POWER);
  s.hidePresses = true;
  s.person(SCAN_POWER);
  TEST_ASSERT_FALSE(s.c->panelVerified());
  s.run(120);
  s.selfOff();
  s.run(3600);
  NO_PRESS(s);
}

void error_code_locks_out() {
  Sim s;
  s.ready();
  s.shows = "E90 ";
  s.run(1);
  MODE(s, Locked);
  s.selfOff();
  s.run(3600);
  NO_PRESS(s);
  TEST_ASSERT_TRUE(s.flash.locked);
  s.boot();  // survives a reboot
  s.run(3600);
  MODE(s, Locked);
  NO_PRESS(s);
}

void error_while_off_or_waiting_locks_out() {
  Sim s;
  s.ready();
  s.selfOff();
  s.run(100);
  s.offShows = "E96 ";
  s.run(3600);
  MODE(s, Locked);
  NO_PRESS(s);
}

void half_readable_error_locks_out() {
  Sim s;
  s.ready();
  s.offShows = "E?? ";
  s.selfOff();
  s.run(3600);
  MODE(s, Locked);
  NO_PRESS(s);
}

void error_cannot_be_cleared_while_shown() {
  Sim s;
  s.ready();
  s.shows = "E95 ";
  s.run(5);
  TEST_ASSERT_NOT_NULL(s.c->clearLockout());
  s.shows = "100F";
  s.run(5);
  TEST_ASSERT_NULL(s.c->clearLockout());
  s.run(1);
  MODE(s, Running);
}

void end_code_waits_longer() {
  Sim s;
  s.ready();
  s.offShows = "END ";
  s.selfOff();
  s.run(29 * 60);
  NO_PRESS(s);
  s.offShows = "    ";
  s.run(120);
  TEST_ASSERT_TRUE(s.power && s.heater);
}

void too_hot_locks_out() {
  Sim s;
  s.ready();
  s.shows = "107F";
  s.run(5);
  MODE(s, Locked);
}

void hot_after_power_on_leaves_heater_off() {
  Sim s;
  s.ready();
  s.selfOff();
  s.shows = "107F";
  s.run(400);
  MODE(s, Locked);
  TEST_ASSERT_EQUAL(0, s.heaterPresses);
}

void top_setting_is_not_too_hot() {
  Sim s;
  s.ready();
  s.shows = "104F";
  s.run(10);
  MODE(s, Running);
  s.shows = "040C";
  s.run(10);
  MODE(s, Running);
  TEST_ASSERT_FLOAT_WITHIN(0.1, 40, s.c->lastTempC());
}

void no_temperature_leaves_heater_off() {
  Sim s;
  s.ready();
  s.selfOff();
  s.shows = "    ";
  s.run(600);
  MODE(s, Locked);
  TEST_ASSERT_EQUAL(0, s.heaterPresses);
}

void unreadable_display_blocks_restart() {
  Sim s;
  s.ready();
  s.offShows = "?? ?";
  s.selfOff();
  s.run(3600);
  NO_PRESS(s);
}

void silent_bus_blocks_restart() {
  Sim s;
  s.ready();
  s.bus = false;
  s.selfOff();
  s.run(3600);
  MODE(s, NoReading);
  s.bus = true;  // came back off: who turned it off is unknown
  s.run(3600);
  MODE(s, Holding);
  NO_PRESS(s);
}

void lost_bus_during_restart_locks_out() {
  Sim s;
  s.ready();
  s.selfOff();
  s.run(305);
  TEST_ASSERT_EQUAL(1, s.powerPresses);
  s.bus = false;
  s.run(60);
  MODE(s, Locked);
  TEST_ASSERT_EQUAL(0, s.heaterPresses);
}

void reboot_while_off_stays_off() {
  Sim s;
  s.ready();
  s.selfOff();
  s.run(60);
  s.boot();
  s.run(3600);
  MODE(s, Holding);
  NO_PRESS(s);
}

void quick_second_shutoff_locks_out() {
  Sim s;
  s.ready();
  s.selfOff();
  s.run(400);
  s.run(20 * 60);
  s.selfOff();
  s.run(3600);
  MODE(s, Locked);
  TEST_ASSERT_EQUAL(1, s.powerPresses);
}

void daily_limit_survives_reboot_then_expires() {
  Sim s;
  s.ready();
  for (int i = 0; i < 2; i++) {
    s.selfOff();
    s.run(2 * 3600);
  }
  TEST_ASSERT_EQUAL(2, s.powerPresses);
  s.boot();
  s.run(120);
  s.selfOff();
  s.run(3600);
  MODE(s, Locked);
  TEST_ASSERT_EQUAL(2, s.powerPresses);

  TEST_ASSERT_NULL(s.c->clearLockout());
  s.run(1);
  MODE(s, Holding);
  s.person(SCAN_POWER);
  s.run(25 * 3600);
  s.selfOff();
  s.run(600);
  TEST_ASSERT_EQUAL(3, s.powerPresses);
}

void ignored_press_is_retried_once_then_locks_out() {
  Sim s;
  s.ready();
  s.deaf = true;
  s.selfOff();
  s.run(3600);
  MODE(s, Locked);
  TEST_ASSERT_EQUAL(2, s.powerPresses);
}

void unsaved_restart_is_not_started() {
  Sim s;
  s.ready();
  s.saveOk = false;
  s.selfOff();
  s.run(3600);
  MODE(s, Locked);
  NO_PRESS(s);
}

void panel_off_during_restart_is_respected() {
  Sim s;
  s.ready();
  s.selfOff();
  s.run(305);
  TEST_ASSERT_TRUE(s.power);
  s.person(SCAN_POWER);
  s.run(3600);
  MODE(s, Holding);
  TEST_ASSERT_FALSE(s.power);
  TEST_ASSERT_FALSE(s.flash.locked);
  TEST_ASSERT_EQUAL(1, s.powerPresses);
}

void test_restart_works_before_enabling() {
  Sim s;
  s.run(2);
  MODE(s, Holding);
  TEST_ASSERT_NULL(s.c->startTest(s.now));
  s.run(60);
  TEST_ASSERT_TRUE(s.power && s.heater);
  TEST_ASSERT_EQUAL(0, s.flash.ageCount);
  TEST_ASSERT_NOT_NULL(s.c->startTest(s.now));  // refused while on
}

void noise_is_not_believed() {
  PanelDecoder d;
  uint64_t t = 1000;
  uint32_t r = 1;
  for (int i = 0; i < 200000; i++) {
    r = r * 1103515245u + 12345u;
    d.onWord(uint16_t(r >> 16), false, t += 1);
    TEST_ASSERT_FALSE(d.state(t).fresh);
  }
}

void blinking_setting_is_not_a_temperature() {
  Sim s;
  s.power = true;
  for (int i = 0; i < 10; i++) {
    s.shows = "104F";
    s.run(0.5);
    TEST_ASSERT_FALSE(s.decoder.state(s.now).tempValid);
    s.shows = "    ";
    s.run(0.5);
  }
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(restarts_with_heater_after_wait);
  RUN_TEST(heater_stays_off_if_person_turned_it_off);
  RUN_TEST(heater_returns_if_it_dropped_before_power);
  RUN_TEST(panel_off_is_respected);
  RUN_TEST(switched_off_never_presses);
  RUN_TEST(switching_off_cancels_the_wait);
  RUN_TEST(cannot_enable_until_presses_are_seen);
  RUN_TEST(missed_panel_press_pauses_restart);
  RUN_TEST(error_code_locks_out);
  RUN_TEST(error_while_off_or_waiting_locks_out);
  RUN_TEST(half_readable_error_locks_out);
  RUN_TEST(error_cannot_be_cleared_while_shown);
  RUN_TEST(end_code_waits_longer);
  RUN_TEST(too_hot_locks_out);
  RUN_TEST(hot_after_power_on_leaves_heater_off);
  RUN_TEST(top_setting_is_not_too_hot);
  RUN_TEST(no_temperature_leaves_heater_off);
  RUN_TEST(unreadable_display_blocks_restart);
  RUN_TEST(silent_bus_blocks_restart);
  RUN_TEST(lost_bus_during_restart_locks_out);
  RUN_TEST(reboot_while_off_stays_off);
  RUN_TEST(quick_second_shutoff_locks_out);
  RUN_TEST(daily_limit_survives_reboot_then_expires);
  RUN_TEST(ignored_press_is_retried_once_then_locks_out);
  RUN_TEST(unsaved_restart_is_not_started);
  RUN_TEST(panel_off_during_restart_is_respected);
  RUN_TEST(test_restart_works_before_enabling);
  RUN_TEST(noise_is_not_believed);
  RUN_TEST(blinking_setting_is_not_a_temperature);
  return UNITY_END();
}
