#include "RestartController.h"

#include <stdio.h>
#include <string.h>

namespace {
constexpr uint16_t DAY_MINUTES = 24 * 60;
constexpr uint64_t PRESS_BEFORE_MS = 3000;  // a panel press this long before a change caused it
constexpr uint64_t PRESS_AFTER_MS = 1000;   // the change can be confirmed just before the press
constexpr uint64_t VERIFY_BEFORE_MS = 1500; // stricter, so one press can't vouch for the next change
constexpr uint64_t HEATER_STEADY_MS = 5000;

bool pressNear(uint64_t press, uint64_t change, uint64_t before = PRESS_BEFORE_MS) {
  return press && press + before >= change && press <= change + PRESS_AFTER_MS;
}
}  // namespace

RestartController::RestartController(Hooks& hooks, const Saved& saved, const Limits& limits)
    : hooks_(hooks), saved_(saved), limits_(limits) {
  if (saved_.ageCount > Saved::MAX_AGES) saved_.ageCount = Saved::MAX_AGES;
  saved_.lockReason[sizeof saved_.lockReason - 1] = 0;
  if (limits_.maxRestartsPerDay > Saved::MAX_AGES) limits_.maxRestartsPerDay = Saved::MAX_AGES;
}

void RestartController::enter(Mode m, uint64_t now, const char* detail) {
  if (mode_ == m && strcmp(detail_, detail) == 0) return;
  hooks_.release();
  mode_ = m;
  enteredMs_ = now;
  attempts_ = 0;
  snprintf(detail_, sizeof detail_, "%s", detail);
  hooks_.log(detail_);
}

bool RestartController::persist() {
  unsavedMinutes_ = 0;
  if (hooks_.save(saved_)) return true;
  hooks_.log("Could not save settings");
  return false;
}

void RestartController::lock(uint64_t now, const char* why) {
  hooks_.release();
  if (!saved_.locked) {
    saved_.locked = true;
    snprintf(saved_.lockReason, sizeof saved_.lockReason, "%s", why);
    persist();
  }
  enter(Mode::Locked, now, saved_.lockReason);
}

// Restart history is aged by powered time only. Time without power is not counted,
// so after a power cut the daily limit is stricter, never looser.
void RestartController::agePast(uint64_t now) {
  while (now - ageTickMs_ >= 60000) {
    ageTickMs_ += 60000;
    if (!saved_.ageCount) continue;
    uint8_t kept = 0;
    for (uint8_t i = 0; i < saved_.ageCount; i++) {
      const uint16_t age = saved_.ageMinutes[i] + 1;
      if (age < DAY_MINUTES) saved_.ageMinutes[kept++] = age;
    }
    const bool expired = kept != saved_.ageCount;
    saved_.ageCount = kept;
    if (++unsavedMinutes_ >= 60 || expired) persist();
  }
}

// The spa never turns itself on, so every "on" that this controller did not cause was a
// person at the panel. That makes it possible to check, for good, that panel presses are
// visible. Without that, a person's "off" would look like a self shut-off.
void RestartController::trackPanelPresses(uint64_t now, const PanelState& p) {
  if (havePower_ && p.powerOn != lastPower_) {
    const bool ours = p.powerOn && mode_ == Mode::StartingPower && attempts_ > 0;
    checkPressAt_ = ours ? 0 : now + PRESS_AFTER_MS;
    changeMs_ = now;
    changeToOn_ = p.powerOn;
  }
  havePower_ = true;
  lastPower_ = p.powerOn;

  if (checkPressAt_ && now >= checkPressAt_) {
    checkPressAt_ = 0;
    if (pressNear(p.panelPowerMs, changeMs_, VERIFY_BEFORE_MS)) {
      if (saved_.pressesVerified < VERIFY_COUNT) {
        saved_.pressesVerified++;
        hooks_.log("Saw the Power press on the panel");
        persist();
      }
    } else if (changeToOn_ && saved_.pressesVerified) {
      saved_.pressesVerified = 0;
      hooks_.log("Missed a Power press on the panel. Automatic restart is paused until it is checked again");
      persist();
    }
  }
  if (p.panelPowerStuck && saved_.pressesVerified) {
    saved_.pressesVerified = 0;
    hooks_.log("The Power button reads as held down. Automatic restart is paused until it is checked again");
    persist();
  }
}

// Remember whether to turn the heater back on. A person switching it off clears that.
void RestartController::trackHeater(uint64_t now, const PanelState& p) {
  if (!p.powerOn) {
    lastHeater_ = false;
    heaterDropMs_ = 0;
    return;
  }
  if (p.heaterActive) {
    if (!lastHeater_) heaterSince_ = now;
    if (now - heaterSince_ >= HEATER_STEADY_MS) heaterWanted_ = true;
    heaterDropMs_ = 0;
  } else {
    if (lastHeater_) heaterDropMs_ = now;
    if (heaterDropMs_ && pressNear(p.panelHeaterMs, heaterDropMs_)) heaterWanted_ = false;
  }
  lastHeater_ = p.heaterActive;
}

bool RestartController::panelTurnedOff(const PanelState& p) const {
  return pressNear(p.panelPowerMs, offSince_);
}

void RestartController::tick(uint64_t now, const PanelState& p) {
  panel_ = p;
  agePast(now);

  if (!p.fresh) {
    // Presses during a gap are invisible, so nothing seen before it can be relied on.
    onSince_ = offSince_ = 0;
    armed_ = havePower_ = lastHeater_ = false;
    checkPressAt_ = heaterDropMs_ = 0;
    if (saved_.locked) enter(Mode::Locked, now, saved_.lockReason);
    else if (restarting()) lock(now, "Lost the panel reading during a restart");
    else enter(Mode::NoReading, now, "Can't read the panel");
    return;
  }

  trackPanelPresses(now, p);
  if (p.powerOn) {
    if (!onSince_) {
      onSince_ = now;
      if (!restarting()) {
        heaterWanted_ = false;
        haveTemp_ = false;
      }
    }
    offSince_ = 0;
    armed_ = now - onSince_ >= limits_.armMs;
  } else {
    if (!offSince_) offSince_ = now;
    onSince_ = 0;
  }
  trackHeater(now, p);
  if (p.tempValid) {
    haveTemp_ = true;
    lastTempC_ = p.tempC;
    tempMs_ = now;
  }

  if (!saved_.locked) {
    char why[80];
    if (p.fault == Fault::ECode) {
      snprintf(why, sizeof why, "The panel shows %.3s. Fix the cause before clearing this", p.display);
      lock(now, why);
    } else if (p.tempValid && p.tempC > limits_.maxTempC) {
      snprintf(why, sizeof why, "The water reads too hot: %.0f C (%.0f F)", double(p.tempC),
               double(p.tempC * 9 / 5 + 32));
      lock(now, why);
    }
  }
  if (saved_.locked) {
    enter(Mode::Locked, now, saved_.lockReason);
    return;
  }

  if (p.powerOn && !restarting()) {
    enter(Mode::Running, now, "The spa is on");
    return;
  }

  switch (mode_) {
    case Mode::NoReading:
      hold(now, "The spa was already off when I started reading the panel");
      break;

    case Mode::Running:
      enter(Mode::ConfirmingOff, now, "The spa just went off");
      break;

    case Mode::ConfirmingOff:
      if (now - offSince_ >= limits_.confirmOffMs) decideAfterOff(now, p);
      break;

    case Mode::Waiting:
      if (!panelVerified()) {
        hold(now, "Panel presses need checking again before a restart");
      } else if (p.displayUnreadable) {
        waitFrom_ = now;  // it may be a fault code: start the wait again
      } else {
        if (p.fault == Fault::End72h && delay_ < limits_.endDelayMs) delay_ = limits_.endDelayMs;
        if (now - waitFrom_ >= delay_) beginRestart(now);
      }
      break;

    case Mode::StartingPower:
      if (p.powerOn) enter(Mode::Settling, now, "Power is on. Checking the temperature");
      else pressStep(now, p, Button::Power, "The spa did not turn on when asked");
      break;

    case Mode::Settling:
    case Mode::StartingHeater:
      if (!p.powerOn) {
        // Give a panel press time to be confirmed before deciding who did this.
        if (now - offSince_ < PRESS_AFTER_MS) {
          hooks_.release();
        } else if (panelTurnedOff(p)) {
          hold(now, "Turned off at the panel");
        } else {
          lock(now, "The spa shut off again during a restart");
        }
      } else if (mode_ == Mode::Settling) {
        if (now - enteredMs_ >= limits_.settleTimeoutMs) {
          lock(now, "No temperature reading after a restart, so the heater was left off");
        } else if (now - enteredMs_ >= limits_.settleMs && tempMs_ > enteredMs_ && p.tempValid) {
          if (heaterWanted_ && !p.heaterActive) enter(Mode::StartingHeater, now, "Turning on the heater");
          else enter(Mode::Running, now, "The spa is back on");
        }
      } else if (p.heaterActive) {
        enter(Mode::Running, now, "The spa and heater are back on");
      } else {
        pressStep(now, p, Button::Heater, "The heater did not turn on when asked");
      }
      break;

    case Mode::Holding:
      break;
    case Mode::Locked:  // just cleared, with the spa off
      hold(now, "Lockout cleared. Turn the spa on at the panel");
      break;
  }
}

void RestartController::decideAfterOff(uint64_t now, const PanelState& p) {
  if (panelTurnedOff(p)) return hold(now, "Turned off at the panel");
  if (!saved_.enabled) return hold(now, "Shut itself off. Automatic restart is switched off");
  if (!panelVerified()) return hold(now, "Shut off, but panel presses are not checked yet");
  for (uint8_t i = 0; i < saved_.ageCount; i++)
    if (saved_.ageMinutes[i] < limits_.minRunMinutes)
      return lock(now, "Shut off again too soon after a restart");
  if (saved_.ageCount >= limits_.maxRestartsPerDay) return lock(now, "Reached the daily restart limit");
  if (!armed_) return hold(now, "Shut off within a minute of being turned on");
  if (!haveTemp_) return hold(now, "Shut off before I had a temperature reading");

  waitFrom_ = offSince_;
  delay_ = p.fault == Fault::End72h ? limits_.endDelayMs : limits_.restartDelayMs;
  enter(Mode::Waiting, now, p.fault == Fault::End72h ? "Shut off at the 72-hour limit (END). Waiting"
                                                     : "Shut itself off. Waiting to restart");
}

void RestartController::beginRestart(uint64_t now) {
  // Count it before pressing anything, so a crash cannot lead to uncounted restarts.
  saved_.ageMinutes[saved_.ageCount++] = 0;
  if (!persist()) return lock(now, "Could not record the restart, so it was not started");
  enter(Mode::StartingPower, now, "Turning the spa on");
}

void RestartController::pressStep(uint64_t now, const PanelState& p, Button b, const char* failure) {
  if (attempts_ && now - pressedMs_ < limits_.pressTimeoutMs) {
    if (p.beeping) hooks_.release();  // the spa heard it: holding longer could press twice
    return;
  }
  if (attempts_ >= limits_.pressAttempts) return lock(now, failure);
  if (p.beeping || p.displayUnreadable) {
    if (now - enteredMs_ >= limits_.settleTimeoutMs) lock(now, failure);
    return;
  }
  attempts_++;
  pressedMs_ = now;
  hooks_.press(b);
}

const char* RestartController::setEnabled(bool on) {
  if (on && !panelVerified())
    return "First press Power on the spa's own panel to turn it off and on again, so I can check that I see it";
  if (saved_.enabled != on) {
    saved_.enabled = on;
    hooks_.log(on ? "Automatic restart switched on" : "Automatic restart switched off");
    if (!persist() && on) {
      saved_.enabled = false;
      return "Could not save the setting";
    }
  }
  if (!on && (mode_ == Mode::Waiting || restarting())) hold(enteredMs_, "Restart cancelled");
  return nullptr;
}

const char* RestartController::clearLockout() {
  if (!saved_.locked) return "There is no lockout";
  if (panel_.fresh && panel_.fault == Fault::ECode) return "The panel still shows a fault code";
  saved_.locked = false;
  saved_.lockReason[0] = 0;
  hooks_.log("Lockout cleared");
  persist();
  return nullptr;
}

const char* RestartController::startTest(uint64_t now) {
  if (saved_.locked) return "Clear the lockout first";
  if (!panel_.fresh) return "Can't read the panel";
  if (mode_ != Mode::Holding || panel_.powerOn) return "Turn the spa off at its panel first";
  if (panel_.displayUnreadable) return "Can't read the panel's display";
  heaterWanted_ = true;
  enter(Mode::StartingPower, now, "Test: turning the spa on");
  return nullptr;
}
