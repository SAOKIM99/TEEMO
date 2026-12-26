#pragma once
#include "Face.h"
#include "Motion.h"

namespace teemo {

enum Mode : uint8_t { MODE_DANCE, MODE_FACE, MODE_MUSIC, MODE_COUNT };

// Quyết định robot làm gì từ hai cảm biến chạm. Gọi đều đặn, không bao giờ chờ.
//   chạm một bên:            động tác hoặc nét mặt kế tiếp (phải) / trước đó (trái)
//   chạm nhanh cả hai bên:   vuốt ve, robot tỏ ra yêu thích rồi trở lại ngẫu nhiên
//   giữ cả hai bên 3 giây:   đổi chế độ
// Cảm biến khoảng cách nhìn chếch xuống mặt bàn phía trước. Số đo ngắn hẳn đi là có vật chắn,
// dài hẳn ra là mép bàn: cả hai đều làm robot giật mình và lùi lại.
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

  // Báo số đo mới nhất. Không thấy gì trong tầm đo là FAR, cảm biến không hoạt động là NO_SENSOR.
  static constexpr int NO_SENSOR = -1, FAR = 4000;
  void see(int mm) { seen_ = mm; }
  // Nét mặt cần kêu thành tiếng kể từ lần hỏi trước, hoặc -1.
  int takeSound() { const int s = sound_; sound_ = -1; return s; }

  void setMode(uint8_t mode);
  void choose(int move);  // âm = để robot tự chọn
  void setFace(uint8_t mood);

 private:
  void touch(float dt, bool left, bool right);
  void tap(int step);
  void pat();
  void watch(float dt);
  void startle(uint8_t mood);
  void retreat();
  void dance(float dt);
  uint32_t next(uint32_t range);
  float between(float lo, float hi);

  Motion motion_;
  uint8_t mode_ = MODE_DANCE, mood_ = MOOD_SLEEPY, faceMood_ = MOOD_NORMAL;
  bool random_ = true;
  int selected_ = 0;
  uint8_t recent_[6] = {255, 255, 255, 255, 255, 255};
  float wait_ = 0, lookX_ = 0;
  float moodTime_ = 0;   // thời gian còn giữ nét mặt phản ứng (được vuốt ve, giật mình)

  int seen_ = NO_SENSOR;
  float floor_ = 0;      // khoảng cách tới mặt bàn khi đứng yên, 0 = chưa biết
  float still_ = 0;      // đã đứng yên bao lâu
  float nearFor_ = 0, farFor_ = 0, clearFor_ = 0;
  bool near_ = false, edge_ = false;
  int retreats_ = 0;     // đã lùi mấy lần mà vẫn thấy mép bàn
  int sound_ = -1;
  bool resting_ = true;

  float held_ = 0;       // thời gian từ lúc bắt đầu chạm
  float bothHeld_ = 0;
  bool touching_ = false, sawBoth_ = false, handled_ = false;
  int side_ = 0;
  uint32_t seed_ = 1;
};

}  // namespace teemo
