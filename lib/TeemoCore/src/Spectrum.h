#pragma once
#include "Face.h"

namespace teemo {

// Đổi một cửa sổ mẫu micro thành BAR_COUNT cột 0..1, tự chỉnh độ nhạy theo âm lượng phòng.
class Spectrum {
 public:
  static constexpr int SAMPLES = 256;
  static constexpr int RATE = 8000;  // Hz

  float* samples() { return re_; }
  // dt là thời gian từ lần gọi trước, tính bằng giây
  void process(float dt);
  const float* bars() const { return bars_; }

 private:
  float re_[SAMPLES] = {}, im_[SAMPLES] = {};
  float bars_[BAR_COUNT] = {};
  float level_ = 0;
};

}  // namespace teemo
