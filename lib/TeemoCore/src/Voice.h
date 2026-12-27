#pragma once
#include <stdint.h>

#include "Face.h"

namespace teemo {

// Tạo tiếng kêu ngắn cho từng nét mặt, tính ra mẫu âm thanh thay vì phát file.
class Voice {
 public:
  static constexpr int RATE = 16000;

  // Bắt đầu tiếng kêu của một nét mặt, cắt êm tiếng đang phát. Vài nét mặt cố ý không có tiếng.
  void say(uint8_t mood);
  bool busy() const { return note_ < count_ || gain_ > 0; }
  // Ghi count mẫu, im lặng nếu không có gì để phát. volume từ 0 tới 1.
  void render(int16_t* out, int count, float volume);

  struct Note {
    uint16_t from, to;  // Hz, trượt từ đầu tới cuối nốt; 0 = nghỉ
    uint16_t ms;
  };

 private:
  const Note* notes_ = nullptr;
  int note_ = 0, count_ = 0, sample_ = 0;
  const Note* next_ = nullptr;
  int nextCount_ = 0;
  float phase_ = 0, gain_ = 0;
};

}  // namespace teemo
