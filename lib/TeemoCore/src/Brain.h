#pragma once
#include "Balance.h"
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
// Cảm biến chuyển động cho biết robot bị nhấc lên, lắc, ngã hay gõ nhẹ. Khi chân không còn đứng vững
// trên bàn thì robot không nhảy, và khi ngã thì thả lỏng cả bốn servo.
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
  // Báo số đo chuyển động mới nhất, tapped là vừa có cú gõ kể từ lần báo trước.
  void feel(const MotionSample& sample, bool tapped);
  void feelNothing();  // cảm biến chuyển động không hoạt động
  // Đang ngã: phải ngắt xung servo để chân không bị kẹt.
  bool limp() const { return balance_.fallen(); }
  float tilt() const { return balance_.tilt(); }
  // Nét mặt cần kêu thành tiếng kể từ lần hỏi trước, hoặc -1.
  int takeSound();

  void setMode(uint8_t mode);
  void choose(int move);  // âm = để robot tự chọn
  void setFace(uint8_t mood);

 private:
  void touch(float dt, bool left, bool right);
  void tap(int step);
  void pat();
  void watch(float dt);
  void balance(float dt);
  void react(uint8_t mood, float seconds);
  bool offGround() const { return lifted_ || shaken_ || fallen_; }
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
  float soundFor_ = 0;   // loa còn rung thân robot, đừng tưởng là bị gõ

  Balance balance_;
  MotionSample sample_ = {};
  bool feeling_ = false, tapped_ = false;
  bool uneasy_ = false;  // thân đang động đậy lạ, chờ rõ rồi mới nhảy tiếp
  bool lifted_ = false, shaken_ = false, fallen_ = false;
  float untouched_ = 0;  // đã bao lâu không ai chạm vào hai cảm biến trên đầu
  float tapWait_ = 0;    // vừa bị gõ, chờ xem có phải là chạm hoặc nhấc lên không
  bool resting_ = true;

  float held_ = 0;       // thời gian từ lúc bắt đầu chạm
  float bothHeld_ = 0;
  bool touching_ = false, sawBoth_ = false, handled_ = false;
  int side_ = 0;
  uint32_t seed_ = 1;
};

}  // namespace teemo
