#pragma once
#include <Wire.h>

// PCA9685: phát xung cho 4 servo qua I2C, 12 bit. Ở 50 Hz mỗi nấc là 4,88 µs, khoảng 0,5 độ.
class ServoDriver {
 public:
  static constexpr int CHANNELS = 4;

  // Trả về false nếu chip không trả lời.
  bool begin(TwoWire& wire, uint8_t address, float clockHz) {
    wire_ = &wire;
    address_ = address;
    const int divider = lroundf(clockHz / (STEPS * 50.0f));
    ticksPerUs_ = clockHz / divider / 1000000;
    // Bộ chia chỉ ghi được khi chip ngủ; sau khi đánh thức cần 500 µs để dao động ổn định
    if (!write(MODE1, SLEEP) || !write(PRESCALE, divider - 1) || !write(MODE2, TOTEM_POLE) ||
        !write(MODE1, AUTO_INCREMENT))
      return false;
    delayMicroseconds(500);
    return true;
  }

  // Ghi cả 4 kênh trong một lần truyền để các khớp đổi góc cùng lúc.
  bool setPulses(const float (&us)[CHANNELS]) {
    wire_->beginTransmission(address_);
    wire_->write(LED0);
    for (float pulse : us) {
      const uint16_t off = lroundf(pulse * ticksPerUs_);
      wire_->write(0);
      wire_->write(0);
      wire_->write(off & 0xFF);
      wire_->write(off >> 8);
    }
    return wire_->endTransmission() == 0;
  }

  // Ngắt hẳn xung: servo thả lỏng, không gồng nữa.
  bool release() {
    wire_->beginTransmission(address_);
    wire_->write(LED0);
    for (int i = 0; i < CHANNELS; i++) {
      wire_->write(0);
      wire_->write(0);
      wire_->write(0);
      wire_->write(FULL_OFF);
    }
    return wire_->endTransmission() == 0;
  }

 private:
  static constexpr int STEPS = 4096;
  static constexpr uint8_t MODE1 = 0x00, MODE2 = 0x01, LED0 = 0x06, PRESCALE = 0xFE;
  static constexpr uint8_t SLEEP = 0x10, AUTO_INCREMENT = 0x20, TOTEM_POLE = 0x04, FULL_OFF = 0x10;

  bool write(uint8_t reg, uint8_t value) {
    wire_->beginTransmission(address_);
    wire_->write(reg);
    wire_->write(value);
    return wire_->endTransmission() == 0;
  }

  TwoWire* wire_ = nullptr;
  uint8_t address_ = 0;
  float ticksPerUs_ = 0;
};
