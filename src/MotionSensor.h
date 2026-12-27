#pragma once
#include <Wire.h>

#include "Balance.h"

// LSM6DSL: gia tốc và con quay qua I2C. Chip tự nhận cú gõ rồi báo bằng một xung ở chân INT1.
class MotionSensor {
 public:
  // Trả về false nếu chip không trả lời.
  bool begin(TwoWire& wire, uint8_t address) {
    wire_ = &wire;
    address_ = address;
    uint8_t id = 0;
    if (!read(WHO_AM_I, &id, 1) || id != ID || !write(CTRL3_C, RESET)) return false;
    delay(5);
    // Phần nhận cú gõ theo mẫu trong AN5040 của ST: lấy mẫu 416 Hz, đủ ba trục
    return write(CTRL3_C, BLOCK_UPDATE | AUTO_INCREMENT) && write(CTRL1_XL, ODR_416HZ | ACCEL_4G) &&
           write(CTRL2_G, ODR_416HZ | GYRO_1000DPS) && write(TAP_CFG, TAP_ALL_AXES) &&
           write(TAP_THS_6D, TAP_THRESHOLD) && write(INT_DUR2, TAP_WINDOWS) && write(WAKE_UP_THS, SINGLE_TAP_ONLY) &&
           write(MD1_CFG, INT1_SINGLE_TAP);
  }

  bool read(teemo::MotionSample& sample) {
    uint8_t raw[12];
    if (!read(OUTX_L_G, raw, sizeof(raw))) return false;
    bool alive = false;
    for (int i = 0; i < 3; i++) {
      const int16_t turn = raw[2 * i] | raw[2 * i + 1] << 8, push = raw[2 * i + 6] | raw[2 * i + 7] << 8;
      sample.gyro[i] = turn * 0.035f;
      sample.accel[i] = push * 0.000122f;
      alive |= push != 0;
    }
    return alive;  // chip vừa mất điện rồi có lại thì trả về toàn số 0, phải cài đặt lại
  }

 private:
  static constexpr uint8_t WHO_AM_I = 0x0F, CTRL1_XL = 0x10, CTRL2_G = 0x11, CTRL3_C = 0x12, OUTX_L_G = 0x22,
                           TAP_CFG = 0x58, TAP_THS_6D = 0x59, INT_DUR2 = 0x5A, WAKE_UP_THS = 0x5B, MD1_CFG = 0x5E;
  static constexpr uint8_t ID = 0x6A, RESET = 0x01, BLOCK_UPDATE = 0x40, AUTO_INCREMENT = 0x04;
  static constexpr uint8_t ODR_416HZ = 0x60, ACCEL_4G = 0x08, GYRO_1000DPS = 0x08;
  static constexpr uint8_t TAP_ALL_AXES = 0x8E, TAP_WINDOWS = 0x06, SINGLE_TAP_ONLY = 0x00, INT1_SINGLE_TAP = 0x40;
  static constexpr uint8_t TAP_THRESHOLD = 5;  // mỗi nấc 0,125 g; tăng lên nếu robot hay giật mình vô cớ

  bool write(uint8_t reg, uint8_t value) {
    wire_->beginTransmission(address_);
    wire_->write(reg);
    wire_->write(value);
    return wire_->endTransmission() == 0;
  }

  bool read(uint8_t reg, uint8_t* out, size_t count) {
    wire_->beginTransmission(address_);
    wire_->write(reg);
    if (wire_->endTransmission(false) != 0 || wire_->requestFrom(address_, count) != count) return false;
    for (size_t i = 0; i < count; i++) out[i] = wire_->read();
    return true;
  }

  TwoWire* wire_ = nullptr;
  uint8_t address_ = 0;
};
