#include "hw_driver.h"

#include <Arduino.h>
#include <esp_idf_version.h>
#include <esp_task_wdt.h>
#include "pins.h"

namespace {

constexpr uint8_t kPwmResolutionBits = 8;
constexpr uint32_t kPwmMaxDuty = (1U << kPwmResolutionBits) - 1U;  // 255
constexpr uint32_t kPumpPwmFreqHz = 1000;
constexpr uint32_t kBacklightPwmFreqHz = 5000;

#if !defined(ESP_ARDUINO_VERSION_MAJOR) || (ESP_ARDUINO_VERSION_MAJOR < 3)
constexpr uint8_t kPumpLedcChannel = 0;
constexpr uint8_t kBacklightLedcChannel = 1;
#endif

constexpr uint32_t kWdtTimeoutSec = 8;

bool g_lastActiveHigh = true;
bool g_pumpLedcAttached = false;
bool g_wdtSubscribed = false;

void writePumpDcLevel(uint8_t level) {
  // Pre-load GPIO output register before detaching LEDC so transition stays glitch-free.
  digitalWrite(PIN_PUMP, level);
  if (g_pumpLedcAttached) {
#if defined(ESP_ARDUINO_VERSION_MAJOR) && (ESP_ARDUINO_VERSION_MAJOR >= 3)
    ledcDetach(PIN_PUMP);
#else
    ledcDetachPin(PIN_PUMP);
#endif
    g_pumpLedcAttached = false;
  }
  pinMode(PIN_PUMP, OUTPUT);
  digitalWrite(PIN_PUMP, level);
}

void writePumpPwmDuty(uint32_t duty) {
#if defined(ESP_ARDUINO_VERSION_MAJOR) && (ESP_ARDUINO_VERSION_MAJOR >= 3)
  if (!g_pumpLedcAttached) {
    ledcAttach(PIN_PUMP, kPumpPwmFreqHz, kPwmResolutionBits);
    g_pumpLedcAttached = true;
  }
  ledcWrite(PIN_PUMP, duty);
#else
  ledcWrite(kPumpLedcChannel, duty);
  if (!g_pumpLedcAttached) {
    ledcAttachPin(PIN_PUMP, kPumpLedcChannel);
    g_pumpLedcAttached = true;
  }
#endif
}

void writeBacklightRawDuty(uint32_t duty) {
#if defined(ESP_ARDUINO_VERSION_MAJOR) && (ESP_ARDUINO_VERSION_MAJOR >= 3)
  ledcWrite(PIN_BACKLIGHT, duty);
#else
  ledcWrite(kBacklightLedcChannel, duty);
#endif
}

void ensureWatchdogSubscribed() {
  if (g_wdtSubscribed) {
    return;
  }
  if (esp_task_wdt_status(nullptr) == ESP_OK) {
    g_wdtSubscribed = true;
  } else {
    g_wdtSubscribed = (esp_task_wdt_add(nullptr) == ESP_OK);
  }
}

}  // namespace

void hwInit(const RefillerConfig& cfg) {
  g_lastActiveHigh = cfg.driverActiveHigh;
  g_pumpLedcAttached = false;

  // Keep PIN_PUMP as plain GPIO OUTPUT at the inactive DC level on boot;
  // LEDC is attached on demand only for partial PWM (<100%), preventing boot glitches.
  const uint8_t inactiveLevel = cfg.driverActiveHigh ? LOW : HIGH;
  writePumpDcLevel(inactiveLevel);

  pinMode(PIN_FLOAT_HIGH, INPUT_PULLUP);
  pinMode(PIN_FLOAT_LOW, INPUT);  // GPIO 35 is input-only without internal pull-up.

#if defined(ESP_ARDUINO_VERSION_MAJOR) && (ESP_ARDUINO_VERSION_MAJOR >= 3)
  ledcAttach(PIN_BACKLIGHT, kBacklightPwmFreqHz, kPwmResolutionBits);
#else
  ledcSetup(kPumpLedcChannel, kPumpPwmFreqHz, kPwmResolutionBits);
  ledcSetup(kBacklightLedcChannel, kBacklightPwmFreqHz, kPwmResolutionBits);
  ledcAttachPin(PIN_BACKLIGHT, kBacklightLedcChannel);
#endif

  hwApplyPump(false, 0, cfg.driverActiveHigh);
  hwSetBacklight(100);

#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(5, 0, 0)
  esp_task_wdt_config_t twdtConfig{};
  twdtConfig.timeout_ms = kWdtTimeoutSec * 1000U;
  twdtConfig.idle_core_mask = 0;
  twdtConfig.trigger_panic = true;
  if (esp_task_wdt_reconfigure(&twdtConfig) == ESP_ERR_INVALID_STATE) {
    esp_task_wdt_init(&twdtConfig);
  }
#else
  esp_task_wdt_init(kWdtTimeoutSec, true);
#endif

  ensureWatchdogSubscribed();
}

SensorInput hwReadSensors() {
  SensorInput input{};
  input.lowFloatClosed = (digitalRead(PIN_FLOAT_LOW) == LOW);
  input.highFloatClosed = (digitalRead(PIN_FLOAT_HIGH) == LOW);
  return input;
}

void hwApplyPump(bool on, uint8_t dutyPct, bool activeHigh) {
  g_lastActiveHigh = activeHigh;

  if (!on || dutyPct == 0U) {
    writePumpDcLevel(activeHigh ? LOW : HIGH);
    return;
  }

  if (dutyPct >= 100U) {
    writePumpDcLevel(activeHigh ? HIGH : LOW);
    return;
  }

  const uint32_t rawDuty = (static_cast<uint32_t>(dutyPct) * kPwmMaxDuty + 50U) / 100U;
  const uint32_t ledcDuty = activeHigh ? rawDuty : (kPwmMaxDuty - rawDuty);
  writePumpPwmDuty(ledcDuty);
}

void hwSetBacklight(uint8_t pct) {
  const uint8_t clampedPct = (pct > 100U) ? 100U : pct;
  const uint32_t duty = (static_cast<uint32_t>(clampedPct) * kPwmMaxDuty + 50U) / 100U;
  writeBacklightRawDuty(duty);
}

void hwFeedWatchdog() {
  if (g_wdtSubscribed) {
    esp_task_wdt_reset();
  }
}

void hwSetWatchdogEnabled(bool enabled) {
  if (!enabled) {
    // Guarantee pump is OFF before suspending watchdog supervision.
    hwApplyPump(false, 0, g_lastActiveHigh);
    if (g_wdtSubscribed) {
      esp_task_wdt_delete(nullptr);
      g_wdtSubscribed = false;
    }
    return;
  }

  if (!g_wdtSubscribed) {
    ensureWatchdogSubscribed();
    if (g_wdtSubscribed) {
      esp_task_wdt_reset();
    }
  }
}
