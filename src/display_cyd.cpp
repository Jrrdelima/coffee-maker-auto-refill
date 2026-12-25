#include "display_cyd.h"

#include <Arduino.h>
#include <LovyanGFX.hpp>
#include <cstdio>
#include <cstring>

#include "pins.h"

namespace {

constexpr uint32_t kTouchDebounceMs = 200u;
constexpr uint32_t kCalibIntroDelayMs = 800u;
constexpr size_t kMaxUiButtons = 12;

constexpr int16_t kRow1Y = 28;
constexpr int16_t kRow2Y = 82;
constexpr int16_t kRow3Y = 136;
constexpr int16_t kRowH = 48;
constexpr int16_t kValueBoxX = 8;
constexpr int16_t kValueBoxW = 168;

// RGB565 palette for high contrast on 2.8" TN CYD panels.
constexpr uint16_t kColorBg = 0x08A5;
constexpr uint16_t kColorSurface = 0x1947;
constexpr uint16_t kColorBorder = 0x42AD;
constexpr uint16_t kColorText = 0xFFFF;
constexpr uint16_t kColorMuted = 0x9517;
constexpr uint16_t kColorReadyGreen = 0x1407;
constexpr uint16_t kColorWaitTeal = 0x032D;
constexpr uint16_t kColorFillBlue = 0x0354;
constexpr uint16_t kColorWarnAmber = 0xB281;
constexpr uint16_t kColorFaultRed = 0xB8E3;
constexpr uint16_t kColorBtnPrimary = 0x0438;
constexpr uint16_t kColorBtnDanger = 0xD924;
constexpr uint16_t kColorBtnSave = 0x1509;
constexpr uint16_t kColorBtnSecondary = 0x320A;
constexpr uint16_t kColorDotOk = 0x262B;
constexpr uint16_t kColorDotLow = 0xF4E1;
constexpr uint16_t kColorDotFault = 0xEA28;
constexpr uint16_t kColorBlack = 0x0000;

class LGFX : public lgfx::LGFX_Device {
  lgfx::Bus_SPI bus_instance_;
#ifdef CYD_PANEL_ST7789
  lgfx::Panel_ST7789 panel_instance_;
#else
  lgfx::Panel_ILI9341 panel_instance_;
#endif
  lgfx::Touch_XPT2046 touch_instance_;

 public:
  LGFX() {
    {
      auto cfg = bus_instance_.config();
      cfg.spi_host = HSPI_HOST;
      cfg.spi_mode = 0;
      cfg.freq_write = 40000000;
      cfg.freq_read = 16000000;
      cfg.spi_3wire = false;
      cfg.use_lock = true;
      cfg.dma_channel = SPI_DMA_CH_AUTO;
      cfg.pin_sclk = TFT_SCLK;
      cfg.pin_mosi = TFT_MOSI;
      cfg.pin_miso = TFT_MISO;
      cfg.pin_dc = TFT_DC;
      bus_instance_.config(cfg);
      panel_instance_.setBus(&bus_instance_);
    }

    {
      auto cfg = panel_instance_.config();
      cfg.pin_cs = TFT_CS;
      cfg.pin_rst = -1;
      cfg.pin_busy = -1;
      cfg.panel_width = 240;
      cfg.panel_height = 320;
      cfg.offset_x = 0;
      cfg.offset_y = 0;
      cfg.offset_rotation = 0;
      cfg.dummy_read_pixel = 8;
      cfg.dummy_read_bits = 1;
      cfg.readable = true;
      cfg.invert = false;
      cfg.rgb_order = false;
      cfg.dlen_16bit = false;
      cfg.bus_shared = false;
      panel_instance_.config(cfg);
    }

    // Light_PWM is intentionally omitted: hw_driver.cpp owns GPIO 21 LEDC PWM.

    {
      auto cfg = touch_instance_.config();
      cfg.x_min = 0;
      cfg.x_max = 4095;
      cfg.y_min = 0;
      cfg.y_max = 4095;
      cfg.pin_int = TOUCH_IRQ;
      cfg.bus_shared = false;
      cfg.offset_rotation = 0;
      cfg.spi_host = VSPI_HOST;
      cfg.freq = 1000000;
      cfg.pin_sclk = TOUCH_SCLK;
      cfg.pin_mosi = TOUCH_MOSI;
      cfg.pin_miso = TOUCH_MISO;
      cfg.pin_cs = TOUCH_CS;
      touch_instance_.config(cfg);
      panel_instance_.setTouch(&touch_instance_);
    }

    setPanel(&panel_instance_);
  }
};

struct RenderCache {
  bool initialized = false;
  ScreenId screen = ScreenId::MAIN;
  uint8_t configPage = 0;
  RefillerState state = RefillerState::IDLE;
  FillOrigin fillOrigin = FillOrigin::NONE;
  bool lowFloatClosed = false;
  bool highFloatClosed = false;
  bool configHold = false;
  uint32_t elapsedSec = 0;
  uint32_t timeoutSec = 0;
  RefillerConfig cfg{};
};

LGFX g_display;
RenderCache g_cache;
bool g_touchWasPressed = false;
bool g_touchDebounceInit = false;
uint32_t g_lastTouchMs = 0u;

bool configsEqual(const RefillerConfig& a, const RefillerConfig& b) {
  return (a.timeoutAutoSec == b.timeoutAutoSec) &&
         (a.timeoutManualSec == b.timeoutManualSec) &&
         (a.pumpDutyPct == b.pumpDutyPct) &&
         (a.driverActiveHigh == b.driverActiveHigh) &&
         (a.debounceStartTenths == b.debounceStartTenths) &&
         (a.cooldownSec == b.cooldownSec) &&
         (a.screenDimSec == b.screenDimSec);
}

void drawButton(const UiButton& btn, uint16_t bgColor, uint16_t fgColor, uint8_t textSize) {
  const Rect& r = btn.bounds;
  g_display.fillRoundRect(r.x, r.y, r.w, r.h, 6, bgColor);
  g_display.drawRoundRect(r.x, r.y, r.w, r.h, 6, kColorBorder);
  g_display.setTextDatum(lgfx::middle_center);
  g_display.setTextSize(textSize);
  g_display.setTextColor(fgColor, bgColor);
  g_display.drawString(btn.label, r.x + r.w / 2, r.y + r.h / 2);
}

bool isTestPumpDisabled(const FsmSnapshot& fsm) {
  return !fsm.highFloatClosed ||
         fsm.state == RefillerState::FAULT_TIMEOUT ||
         fsm.state == RefillerState::FAULT_SENSOR;
}

uint16_t buttonBgColor(const UiButton& btn, const UiController& ui, const FsmSnapshot& fsm) {
  if (ui.currentScreen() == ScreenId::CONFIG) {
    if (btn.cmd == UiCommand::SAVE_AND_EXIT_CONFIG) {
      return kColorBtnSave;
    }
    if (btn.cmd == UiCommand::FACTORY_RESET) {
      return kColorWarnAmber;
    }
    if (btn.cmd == UiCommand::TEST_PUMP_2S) {
      if (fsm.fillOrigin == FillOrigin::TEST_2S) {
        return kColorFillBlue;
      }
      return isTestPumpDisabled(fsm) ? kColorSurface : kColorBtnPrimary;
    }
    if (btn.cmd == UiCommand::NONE && btn.param == -1 && ui.configPage() == 0) {
      return kColorSurface;
    }
    if (btn.cmd == UiCommand::NONE && btn.param == -2 &&
        (ui.configPage() + 1u) >= CONFIG_PAGE_COUNT) {
      return kColorSurface;
    }
    return kColorBtnSecondary;
  }

  switch (btn.cmd) {
    case UiCommand::MANUAL_FILL:
      return fsm.highFloatClosed ? kColorBtnPrimary : kColorSurface;
    case UiCommand::PAUSE_OR_STOP:
      return (fsm.state == RefillerState::FILLING) ? kColorBtnDanger : kColorWarnAmber;
    case UiCommand::RESUME:
      return kColorBtnSave;
    case UiCommand::RESET_FAULT:
      return kColorFaultRed;
    case UiCommand::ENTER_CONFIG:
    default:
      return kColorBtnSecondary;
  }
}

uint16_t buttonFgColor(const UiButton& btn, const UiController& ui, const FsmSnapshot& fsm) {
  if (ui.currentScreen() == ScreenId::CONFIG) {
    if (btn.cmd == UiCommand::TEST_PUMP_2S &&
        fsm.fillOrigin != FillOrigin::TEST_2S &&
        isTestPumpDisabled(fsm)) {
      return kColorMuted;
    }
    if (btn.cmd == UiCommand::NONE && btn.param == -1 && ui.configPage() == 0) {
      return kColorMuted;
    }
    if (btn.cmd == UiCommand::NONE && btn.param == -2 &&
        (ui.configPage() + 1u) >= CONFIG_PAGE_COUNT) {
      return kColorMuted;
    }
    return kColorText;
  }
  if (btn.cmd == UiCommand::MANUAL_FILL && !fsm.highFloatClosed) {
    return kColorMuted;
  }
  return kColorText;
}

uint8_t buttonTextSize(const UiButton& btn) {
  const int32_t textWidthSize2 = static_cast<int32_t>(std::strlen(btn.label)) * 12;
  return (textWidthSize2 <= (btn.bounds.w - 16)) ? 2 : 1;
}

void drawMainHeader() {
  g_display.fillRect(0, 0, 242, 56, kColorBg);
  g_display.setTextDatum(lgfx::top_left);
  g_display.setTextSize(2);
  g_display.setTextColor(kColorText, kColorBg);
  g_display.drawString("AUTO REFILL", 10, 10);

  g_display.setTextSize(1);
  g_display.setTextColor(kColorMuted, kColorBg);
  g_display.drawString("ABASTECEDOR AUTOMATICO", 10, 34);
}

void drawMainBanner(const FsmSnapshot& fsm) {
  uint16_t bg = kColorReadyGreen;
  const char* text = "PRONTO (CHEIO)";

  switch (fsm.state) {
    case RefillerState::IDLE:
      if (fsm.highFloatClosed) {
        bg = kColorWaitTeal;
        text = "AGUARDANDO";
      } else {
        bg = kColorReadyGreen;
        text = "PRONTO (CHEIO)";
      }
      break;
    case RefillerState::FILLING:
      bg = kColorFillBlue;
      if (fsm.fillOrigin == FillOrigin::TEST_2S) {
        text = "TESTE BOMBA 2S";
      } else if (fsm.fillOrigin == FillOrigin::MANUAL) {
        text = "ENCHENDO (MANUAL)";
      } else {
        text = "ENCHENDO (AUTO)";
      }
      break;
    case RefillerState::PAUSED:
      bg = kColorWarnAmber;
      text = "PAUSADO";
      break;
    case RefillerState::FAULT_TIMEOUT:
      bg = kColorFaultRed;
      text = "ERRO: GALAO VAZIO";
      break;
    case RefillerState::FAULT_SENSOR:
      bg = kColorFaultRed;
      text = "ERRO: SENSOR BOIA";
      break;
  }

  g_display.fillRoundRect(10, 60, 300, 42, 6, bg);
  g_display.drawRoundRect(10, 60, 300, 42, 6, kColorBorder);
  g_display.setTextDatum(lgfx::middle_center);
  g_display.setTextSize(2);
  g_display.setTextColor(kColorText, bg);
  g_display.drawString(text, 160, 81);
}

void drawFloatPill(int16_t x, const char* title, bool lowWaterClosed, bool sensorFault) {
  constexpr int16_t kY = 108;
  constexpr int16_t kW = 90;
  constexpr int16_t kH = 40;

  g_display.fillRoundRect(x, kY, kW, kH, 6, kColorSurface);
  g_display.drawRoundRect(x, kY, kW, kH, 6, sensorFault ? kColorDotFault : kColorBorder);

  g_display.setTextDatum(lgfx::top_left);
  g_display.setTextSize(1);
  g_display.setTextColor(kColorMuted, kColorSurface);
  g_display.drawString(title, x + 8, kY + 6);

  const uint16_t dotColor = sensorFault
                                ? kColorDotFault
                                : (lowWaterClosed ? kColorDotLow : kColorDotOk);
  g_display.fillCircle(x + 12, kY + 26, 4, dotColor);

  g_display.setTextDatum(lgfx::middle_left);
  g_display.setTextSize(2);
  g_display.setTextColor(kColorText, kColorSurface);
  g_display.drawString(lowWaterClosed ? "BAIXO" : "OK", x + 20, kY + 26);
}

void drawMainInfoBox(const FsmSnapshot& fsm, uint32_t elapsedSec, uint32_t timeoutSec) {
  constexpr int16_t kX = 200;
  constexpr int16_t kY = 108;
  constexpr int16_t kW = 110;
  constexpr int16_t kH = 40;

  g_display.fillRoundRect(kX, kY, kW, kH, 6, kColorSurface);
  g_display.drawRoundRect(kX, kY, kW, kH, 6,
                          (fsm.state == RefillerState::FILLING) ? kColorBtnPrimary : kColorBorder);

  if (fsm.state == RefillerState::FILLING) {
    char timerBuf[32];
    std::snprintf(timerBuf, sizeof(timerBuf), "%lus / %lus",
                  static_cast<unsigned long>(elapsedSec),
                  static_cast<unsigned long>(timeoutSec));

    g_display.setTextDatum(lgfx::top_left);
    g_display.setTextSize(1);
    g_display.setTextColor(kColorMuted, kColorSurface);
    g_display.drawString("TEMPO", kX + 8, kY + 6);

    g_display.setTextDatum(lgfx::middle_center);
    g_display.setTextColor(kColorText, kColorSurface);
    g_display.drawString(timerBuf, kX + kW / 2, kY + 23);

    const int16_t barX = kX + 8;
    const int16_t barY = kY + kH - 7;
    const int16_t barW = kW - 16;
    g_display.fillRect(barX, barY, barW, 3, kColorBg);
    if (timeoutSec > 0u) {
      const uint32_t clamped = (elapsedSec < timeoutSec) ? elapsedSec : timeoutSec;
      const int16_t fillW = static_cast<int16_t>((clamped * static_cast<uint32_t>(barW)) / timeoutSec);
      if (fillW > 0) {
        g_display.fillRect(barX, barY, fillW, 3, kColorBtnPrimary);
      }
    }
    return;
  }

  g_display.setTextDatum(lgfx::top_left);
  g_display.setTextSize(1);
  g_display.setTextColor(kColorMuted, kColorSurface);
  g_display.drawString("BOMBA", kX + 8, kY + 6);

  g_display.setTextDatum(lgfx::middle_center);
  g_display.setTextSize(2);
  g_display.setTextColor(kColorMuted, kColorSurface);
  g_display.drawString("OFF", kX + kW / 2, kY + 26);
}

void drawMainButtons(const UiController& ui, const FsmSnapshot& fsm) {
  g_display.fillRect(0, 152, SCREEN_W, SCREEN_H - 152, kColorBg);
  g_display.fillRect(242, 0, SCREEN_W - 242, 56, kColorBg);

  UiButton buttons[kMaxUiButtons];
  const size_t count = ui.getActiveButtons(fsm, buttons, kMaxUiButtons);
  for (size_t i = 0; i < count; ++i) {
    const UiButton& btn = buttons[i];
    drawButton(btn, buttonBgColor(btn, ui, fsm), buttonFgColor(btn, ui, fsm), buttonTextSize(btn));
  }
}

void drawConfigHeader(uint8_t page, const FsmSnapshot& fsm) {
  g_display.fillRect(0, 0, SCREEN_W, 26, kColorSurface);
  g_display.setTextDatum(lgfx::middle_left);
  g_display.setTextSize(2);
  g_display.setTextColor(kColorText, kColorSurface);
  g_display.drawString((fsm.fillOrigin == FillOrigin::TEST_2S) ? "TESTE 2S" : "CONFIG", 8, 13);

  char pageBuf[16];
  std::snprintf(pageBuf, sizeof(pageBuf), "PAG %u/%u",
                static_cast<unsigned>(page + 1u),
                static_cast<unsigned>(CONFIG_PAGE_COUNT));
  g_display.setTextDatum(lgfx::middle_right);
  g_display.setTextColor(kColorMuted, kColorSurface);
  g_display.drawString(pageBuf, SCREEN_W - 8, 13);
}

void drawConfigValueRow(int16_t y, const char* label, const char* value) {
  g_display.fillRoundRect(kValueBoxX, y, kValueBoxW, kRowH, 6, kColorSurface);
  g_display.drawRoundRect(kValueBoxX, y, kValueBoxW, kRowH, 6, kColorBorder);

  g_display.setTextDatum(lgfx::top_left);
  g_display.setTextSize(1);
  g_display.setTextColor(kColorMuted, kColorSurface);
  g_display.drawString(label, kValueBoxX + 8, y + 7);

  g_display.setTextDatum(lgfx::middle_left);
  g_display.setTextSize(2);
  g_display.setTextColor(kColorText, kColorSurface);
  g_display.drawString(value, kValueBoxX + 8, y + 31);
}

void drawConfigValues(uint8_t page, const RefillerConfig& cfg) {
  char buf[24];
  switch (page) {
    case 0:
      std::snprintf(buf, sizeof(buf), "%u s", static_cast<unsigned>(cfg.timeoutAutoSec));
      drawConfigValueRow(kRow1Y, "Timeout Auto", buf);

      std::snprintf(buf, sizeof(buf), "%u s", static_cast<unsigned>(cfg.timeoutManualSec));
      drawConfigValueRow(kRow2Y, "Timeout Manual", buf);

      std::snprintf(buf, sizeof(buf), "%u%%", static_cast<unsigned>(cfg.pumpDutyPct));
      drawConfigValueRow(kRow3Y, "Potencia PWM", buf);
      break;
    case 1:
      drawConfigValueRow(kRow1Y, "Polaridade",
                         cfg.driverActiveHigh ? "ATIVO ALTO" : "ATIVO BAIXO");

      std::snprintf(buf, sizeof(buf), "%u.%u s",
                    static_cast<unsigned>(cfg.debounceStartTenths / 10u),
                    static_cast<unsigned>(cfg.debounceStartTenths % 10u));
      drawConfigValueRow(kRow2Y, "Debounce Inicio", buf);

      std::snprintf(buf, sizeof(buf), "%u s", static_cast<unsigned>(cfg.cooldownSec));
      drawConfigValueRow(kRow3Y, "Cooldown Bomba", buf);
      break;
    case 2:
    default:
      if (cfg.screenDimSec == 0u) {
        std::snprintf(buf, sizeof(buf), "SEMPRE ON");
      } else {
        std::snprintf(buf, sizeof(buf), "%u s", static_cast<unsigned>(cfg.screenDimSec));
      }
      drawConfigValueRow(kRow1Y, "Brilho Auto", buf);
      break;
  }
}

void drawConfigButtons(const UiController& ui, const FsmSnapshot& fsm) {
  UiButton buttons[kMaxUiButtons];
  const size_t count = ui.getActiveButtons(fsm, buttons, kMaxUiButtons);
  for (size_t i = 0; i < count; ++i) {
    const UiButton& btn = buttons[i];
    drawButton(btn, buttonBgColor(btn, ui, fsm), buttonFgColor(btn, ui, fsm), buttonTextSize(btn));
  }
}

void drawCalibrateScreen() {
  g_display.fillScreen(kColorBlack);
  g_display.setTextDatum(lgfx::middle_center);
  g_display.setTextSize(2);
  g_display.setTextColor(kColorText, kColorBlack);
  g_display.drawString("CALIBRACAO", SCREEN_W / 2, SCREEN_H / 2 - 14);

  g_display.setTextSize(1);
  g_display.setTextColor(kColorMuted, kColorBlack);
  g_display.drawString("Toque nos 4 cantos indicados", SCREEN_W / 2, SCREEN_H / 2 + 16);
}

}  // namespace

void displayInit(const TouchCalibration& cal) {
  g_display.init();
  g_display.setRotation(1);
  g_display.fillScreen(kColorBg);

  if (cal.valid) {
    uint16_t calData[8];
    std::memcpy(calData, cal.data, sizeof(calData));
    g_display.setTouchCalibrate(calData);
  }

  g_cache = RenderCache{};
  g_touchWasPressed = false;
  g_touchDebounceInit = false;
  g_lastTouchMs = 0u;
}

bool displayReadTouch(int16_t& x, int16_t& y) {
  int32_t tx = 0;
  int32_t ty = 0;
  if (!g_display.getTouch(&tx, &ty)) {
    g_touchWasPressed = false;
    return false;
  }

  if (g_touchWasPressed) {
    return false;
  }
  g_touchWasPressed = true;

  const uint32_t nowMs = millis();
  if (g_touchDebounceInit &&
      static_cast<uint32_t>(nowMs - g_lastTouchMs) < kTouchDebounceMs) {
    return false;
  }

  if (tx < 0 || tx >= SCREEN_W || ty < 0 || ty >= SCREEN_H) {
    return false;
  }

  g_lastTouchMs = nowMs;
  g_touchDebounceInit = true;
  x = static_cast<int16_t>(tx);
  y = static_cast<int16_t>(ty);
  return true;
}

TouchCalibration displayRunCalibration() {
  drawCalibrateScreen();
  delay(kCalibIntroDelayMs);

  TouchCalibration cal{};
  g_display.calibrateTouch(cal.data, kColorText, kColorBlack, 15);

  bool anyNonZero = false;
  for (uint16_t value : cal.data) {
    if (value != 0u) {
      anyNonZero = true;
      break;
    }
  }
  cal.valid = anyNonZero;

  // Require finger release and cooldown after the final corner tap.
  g_touchWasPressed = true;
  g_touchDebounceInit = true;
  g_lastTouchMs = millis();
  g_cache.initialized = false;
  return cal;
}

void displayRender(const UiController& ui, const FsmSnapshot& fsm,
                   const RefillerConfig& cfg, bool forceRedraw) {
  const ScreenId screen = ui.currentScreen();
  const uint8_t page = ui.configPage();
  const uint32_t elapsedSec = fsm.fillElapsedMs / 1000u;
  const uint32_t timeoutSec = (fsm.activeTimeoutMs + 999u) / 1000u;

  const bool screenChanged = !g_cache.initialized || (screen != g_cache.screen);
  const bool pageChanged = (page != g_cache.configPage);
  const bool stateChanged = (fsm.state != g_cache.state);
  const bool originChanged = (fsm.fillOrigin != g_cache.fillOrigin);
  const bool floatsChanged = (fsm.lowFloatClosed != g_cache.lowFloatClosed) ||
                             (fsm.highFloatClosed != g_cache.highFloatClosed);
  const bool holdChanged = (fsm.configHold != g_cache.configHold);
  const bool timerChanged = (elapsedSec != g_cache.elapsedSec) ||
                            (timeoutSec != g_cache.timeoutSec);
  const bool cfgChanged = !configsEqual(cfg, g_cache.cfg);

  const bool configFloatsChanged = (page == 2u) && floatsChanged;

  const bool fullClear = forceRedraw || screenChanged ||
                         (screen == ScreenId::CONFIG && pageChanged);

  if (!fullClear) {
    if (screen == ScreenId::CALIBRATE) {
      return;
    }
    if (screen == ScreenId::MAIN) {
      const bool layoutChanged = stateChanged || originChanged || floatsChanged || holdChanged;
      const bool fillTimerTick = (fsm.state == RefillerState::FILLING) && timerChanged;
      if (!layoutChanged && !fillTimerTick) {
        return;
      }
    } else if (!cfgChanged && !stateChanged && !originChanged && !configFloatsChanged) {
      return;
    }
  }

  g_display.startWrite();

  if (screen == ScreenId::CALIBRATE) {
    drawCalibrateScreen();
  } else if (screen == ScreenId::MAIN) {
    const bool layoutChanged = fullClear || stateChanged || originChanged ||
                               floatsChanged || holdChanged;
    if (fullClear) {
      g_display.fillScreen(kColorBg);
      drawMainHeader();
    }
    if (layoutChanged) {
      const bool sensorFault = (fsm.state == RefillerState::FAULT_SENSOR);
      drawMainBanner(fsm);
      drawFloatPill(10, "BOIA INF", fsm.lowFloatClosed, sensorFault);
      drawFloatPill(105, "BOIA SUP", fsm.highFloatClosed, sensorFault);
      drawMainInfoBox(fsm, elapsedSec, timeoutSec);
      drawMainButtons(ui, fsm);
    } else if (fsm.state == RefillerState::FILLING && timerChanged) {
      drawMainInfoBox(fsm, elapsedSec, timeoutSec);
    }
  } else {
    if (fullClear) {
      g_display.fillScreen(kColorBg);
      drawConfigHeader(page, fsm);
      drawConfigValues(page, cfg);
      drawConfigButtons(ui, fsm);
    } else {
      if (originChanged || stateChanged) {
        drawConfigHeader(page, fsm);
      }
      if (cfgChanged) {
        drawConfigValues(page, cfg);
      }
      if (originChanged || stateChanged || configFloatsChanged) {
        drawConfigButtons(ui, fsm);
      }
    }
  }

  g_display.endWrite();

  g_cache.initialized = true;
  g_cache.screen = screen;
  g_cache.configPage = page;
  g_cache.state = fsm.state;
  g_cache.fillOrigin = fsm.fillOrigin;
  g_cache.lowFloatClosed = fsm.lowFloatClosed;
  g_cache.highFloatClosed = fsm.highFloatClosed;
  g_cache.configHold = fsm.configHold;
  g_cache.elapsedSec = elapsedSec;
  g_cache.timeoutSec = timeoutSec;
  g_cache.cfg = cfg;
}
