#pragma once

#include <cstdint>

// Atuador e sensores do abastecedor (ESP32-2432S028R / CYD 2.8")
constexpr uint8_t PIN_PUMP = 27;
constexpr uint8_t PIN_FLOAT_HIGH = 22;
constexpr uint8_t PIN_FLOAT_LOW = 35;  // Somente entrada (GPIO34-39 sem pull-up interno)
constexpr uint8_t PIN_BACKLIGHT = 21;

// Barramento SPI do display TFT
constexpr uint8_t TFT_SCLK = 14;
constexpr uint8_t TFT_MOSI = 13;
constexpr uint8_t TFT_MISO = 12;
constexpr uint8_t TFT_CS = 15;
constexpr uint8_t TFT_DC = 2;

// Barramento SPI do controlador de toque XPT2046
constexpr uint8_t TOUCH_SCLK = 25;
constexpr uint8_t TOUCH_MOSI = 32;
constexpr uint8_t TOUCH_MISO = 39;
constexpr uint8_t TOUCH_CS = 33;
constexpr uint8_t TOUCH_IRQ = 36;
