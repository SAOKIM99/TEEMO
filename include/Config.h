#pragma once
#include <stdint.h>

// Mọi thứ phụ thuộc con robot cụ thể nằm ở đây.

// Chân theo sơ đồ mạch V2.1.

// Màn hình TFT 2.01 inch 240x296 (HZ020QPBS01, chip ST7789P3). Trên sơ đồ, chân DC có tên DP_HSPI_MISO.
constexpr uint8_t PIN_TFT_SCK = 14;
constexpr uint8_t PIN_TFT_MOSI = 13;
constexpr uint8_t PIN_TFT_CS = 15;
constexpr uint8_t PIN_TFT_DC = 12;
constexpr uint8_t PIN_TFT_RST = 27;
// Đèn nền màn này cần khoảng 80 mA, chân ESP32 không cấp nổi. IO4 chỉ được điều khiển qua transistor, mức cao là sáng.
constexpr uint8_t PIN_TFT_LED = 4;

// Sơ đồ chỉ ghi TOUCH1 (36) và TOUCH0 (39), không ghi bên nào. Nếu chạm bị ngược thì đổi hai số này.
constexpr uint8_t PIN_TOUCH_L = 36;
constexpr uint8_t PIN_TOUCH_R = 39;

constexpr uint8_t PIN_MIC = 32;

// Loa qua MAX98357
constexpr uint8_t PIN_SPEAKER_DIN = 16;
constexpr uint8_t PIN_SPEAKER_BCLK = 25;
constexpr uint8_t PIN_SPEAKER_LRC = 26;
constexpr int VOLUME = 3;  // lúc mới bật, 0 (tắt) tới 10

// Bus chung của PCA9685 (0x43), cảm biến nghiêng (0x6A) và cảm biến khoảng cách (0x29)
constexpr uint8_t PIN_SDA = 21;
constexpr uint8_t PIN_SCL = 22;
constexpr uint32_t I2C_HZ = 400000;

constexpr uint8_t MOTION_ADDRESS = 0x6A;
constexpr uint8_t PIN_MOTION_INT = 33;  // LSM6DSL báo có cú gõ

constexpr uint8_t SERVO_DRIVER_ADDRESS = 0x43;
// Dao động trong của PCA9685 danh định 25 MHz nhưng mỗi chip lệch vài phần trăm, làm cả bốn servo
// lệch cùng tỉ lệ. Nếu đo được tần số xung khác 50 Hz thì sửa số này: 25000000 * tần số đo được / 50.
constexpr float SERVO_DRIVER_CLOCK = 25000000;

// Chỉnh hình khi màn hiện chưa đúng: 1 xoay 180 độ, 2 soi gương, 4 đổi đỏ với xanh dương, 8 đảo sáng tối,
// 16 dời hình 12 điểm ảnh nếu một mép màn có dải nhiễu.
// Cộng các số lại nếu cần nhiều thứ. Thử nhanh qua Serial bằng lệnh "p", đúng rồi thì ghi vào đây.
constexpr uint8_t PANEL_TWEAK = 0;

// Độ rộng xung ứng với 0 và 180 độ, giữ như bản cũ (mặc định của ESP32Servo)
constexpr int PULSE_MIN = 544;
constexpr int PULSE_MAX = 2400;

struct ServoConfig {
  uint8_t channel;  // SERVO_0..3 trên sơ đồ, SV0..SV3 in trên mạch
  float trim;       // độ bù để robot đứng thẳng, tính bằng độ của servo
  bool reversed;    // true nếu góc servo tăng làm mũi chân xoay sang phải robot, hoặc mép ngoài bàn chân hếch lên
};

// Để false thì robot chỉ đứng thẳng, vì khớp nhận nhầm góc của khớp khác có thể bị kẹt và cháy servo.
// Đổi thành true sau khi đã dò đủ 4 kênh và sửa bảng dưới.
constexpr bool SERVOS_CHECKED = false;

// Thứ tự: hông trái, cổ chân trái, hông phải, cổ chân phải (trái phải của chính robot).
// Số kênh và chiều là phỏng đoán, phải dò bằng lệnh "s" như README. Sơ đồ không ghi kênh nào là khớp nào.
// Chiều tính theo một datasheet SG90 ghi trục quay ngược chiều kim đồng hồ khi xung dài ra, với trục hông
// hướng xuống và trục cổ chân hướng ra sau; datasheet khác lại ghi mâu thuẫn, nên chỉ tin kết quả dò.
constexpr ServoConfig SERVOS[4] = {
    {0, 0, true},
    {1, 0, true},
    {2, 0, true},
    {3, 0, false},
};
