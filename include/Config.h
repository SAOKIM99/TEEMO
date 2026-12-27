#pragma once
#include <stdint.h>

// Mọi thứ phụ thuộc con robot cụ thể nằm ở đây.

constexpr uint8_t PIN_TFT_RST = 16;
constexpr uint8_t PIN_TFT_DC = 17;
constexpr uint8_t PIN_TFT_CS = 5;
constexpr uint8_t PIN_TOUCH_R = 35;
constexpr uint8_t PIN_TOUCH_L = 36;
constexpr uint8_t PIN_MIC = 34;

constexpr uint32_t TFT_HZ = 24000000;
// Màn 1.8 inch này xếp màu theo thứ tự BGR. Nếu trái tim hiện màu xanh thay vì hồng, đổi thành false.
constexpr bool PANEL_BGR = true;

// Độ rộng xung ứng với 0 và 180 độ, giữ như bản cũ (mặc định của ESP32Servo)
constexpr int PULSE_MIN = 544;
constexpr int PULSE_MAX = 2400;

struct ServoConfig {
  uint8_t pin;
  float trim;      // độ bù để robot đứng thẳng ở góc 90
  float min, max;  // giới hạn góc servo sau khi bù
  bool reversed;
};

// Thứ tự: hông trái, cổ chân trái, hông phải, cổ chân phải
constexpr ServoConfig SERVOS[4] = {
    {25, 10, 60, 120, false},
    {27, 10, 10, 180, false},
    {12, 0, 60, 120, false},
    {32, 0, 10, 180, true},
};
