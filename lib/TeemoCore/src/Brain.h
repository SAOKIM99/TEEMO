#pragma once
#include "Face.h"
#include "Motion.h"

namespace teemo {

enum Mode : uint8_t { MODE_DANCE, MODE_FACE, MODE_MUSIC, MODE_COUNT };

// Quyết định robot làm gì từ hai cảm biến chạm. Gọi đều đặn, không bao giờ chờ.
//   chạm một bên:            động tác hoặc nét mặt kế tiếp (phải) / trước đó (trái)
//   chạm nhanh cả hai bên:   vuốt ve, robot tỏ ra yêu thích rồi trở lại ngẫu nhiên
//   giữ cả hai bên 3 giây:   đổi chế độ
class Brain {
 public:
  void begin(uint32_t seed);
  void update(float dt, bool touchLeft, bool touchRight);

  Motion& motion() { return motion_; }
  uint8_t mode() const { return mode_; }
  uint8_t mood() const { return mood_; }
  float lookX() const { return lookX_; }
  bool random() const { return random_; }
  int selected() const { return selected_; }

  void setMode(uint8_t mode);
  void choose(int move);  // âm = để robot tự chọn
  void setFace(uint8_t mood);

 private:
  void touch(float dt, bool left, bool right);
  void tap(int step);
  void pat();
  void dance(float dt);
  uint32_t next(uint32_t range);
  float between(float lo, float hi);

  Motion motion_;
  uint8_t mode_ = MODE_DANCE, mood_ = MOOD_SLEEPY, faceMood_ = MOOD_NORMAL;
  bool random_ = true;
  int selected_ = 0;
  uint8_t recent_[6] = {255, 255, 255, 255, 255, 255};
  float wait_ = 0, petTime_ = 0, lookX_ = 0;
  bool resting_ = true;

  float held_ = 0;       // thời gian từ lúc bắt đầu chạm
  float bothHeld_ = 0;
  bool touching_ = false, sawBoth_ = false, handled_ = false;
  int side_ = 0;
  uint32_t seed_ = 1;
};

}  // namespace teemo
