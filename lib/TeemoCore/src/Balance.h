#pragma once

namespace teemo {

// Một lần đọc cảm biến chuyển động, theo trục của chip.
struct MotionSample {
  float accel[3];  // g
  float gyro[3];   // độ/giây
};

// Đoán thân robot đang bị làm gì từ gia tốc và tốc độ xoay.
// Không cần biết chip xoay hướng nào trên mạch: lúc robot đứng yên, hướng trọng lực được nhớ làm mốc "thẳng đứng".
class Balance {
 public:
  // still: các khớp đã đứng yên, nên mọi rung động còn lại là do bên ngoài.
  // standing: có thể tin là robot đang đứng trên bàn, được phép học mốc thẳng đứng.
  void update(float dt, const MotionSample& sample, bool still, bool standing);
  void reset() { *this = Balance(); }

  bool fallen() const { return fallen_; }
  bool shaken() const { return shaken_; }
  bool moved() const { return moved_ >= MOVED_CONFIRM; }  // khớp đứng yên mà thân vẫn động đậy
  bool stirring() const { return moved_ > 0.05f; }          // có vẻ động đậy nhưng chưa chắc
  float calmFor() const { return calmFor_; }
  float tilt() const;                                      // độ lệch so với lúc đứng, âm = chưa biết

 private:
  static constexpr float MOVED_CONFIRM = 0.35f;
  void checkFall(float dt);

  float gravity_[3] = {}, upright_[3] = {}, bias_[3] = {}, slowGyro_[3] = {}, slowPush_[3] = {};
  bool started_ = false, uprightKnown_ = false, fallen_ = false, shaken_ = false;
  float shake_ = 0, moved_ = 0, calmFor_ = 0, tiltedFor_ = 0, straightFor_ = 0;
};

}  // namespace teemo
