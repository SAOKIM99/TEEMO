#include "Balance.h"

#include <math.h>

namespace teemo {

namespace {
constexpr float DEGREES = 57.29578f;
constexpr float FALL_TILT = 50, STAND_TILT = 25;       // độ
constexpr float FALL_CONFIRM = 0.08f, STAND_CONFIRM = 0.6f;  // giây
constexpr float FLAT = 0.8f;   // mạch dựng đứng trong đầu, nên trục z của chip chỉ chịu trọng lực khi robot nằm
constexpr float UPRIGHT_Z = 0.4f;
constexpr float LEARN_AFTER = 1;
// Lắc bằng tay. Robot tự nhảy cũng xoay và nảy nên lúc đó phải mạnh hơn hẳn mới tính.
constexpr float SHAKE_PUSH = 0.5f, SHAKE_TURN = 150, DANCE_PUSH = 1.2f, DANCE_TURN = 400;
constexpr float SHAKE_CONFIRM = 0.4f, SHAKE_MAX = 0.8f;
constexpr float MOVED_TURN = 5, MOVED_PUSH = 0.08f;
constexpr float BIAS_MAX = 15;  // con quay đứng yên vẫn báo lệch vài độ/giây

float length(const float v[3]) { return sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); }
float follow(float dt, float seconds) { return dt / (seconds + dt); }
}  // namespace

float Balance::tilt() const {
  const float size = length(gravity_) * length(upright_);
  if (!uprightKnown_ || size < 0.01f) return -1;
  const float dot = gravity_[0] * upright_[0] + gravity_[1] * upright_[1] + gravity_[2] * upright_[2];
  return acosf(fmaxf(-1, fminf(1, dot / size))) * DEGREES;
}

void Balance::checkFall(float dt) {
  const float angle = tilt(), size = length(gravity_);
  const float z = size > 0.3f ? fabsf(gravity_[2]) / size : 0;
  const bool tilted = angle >= 0 ? angle > FALL_TILT : z > FLAT;
  const bool straight = angle >= 0 ? angle < STAND_TILT : z < UPRIGHT_Z;
  tiltedFor_ = tilted ? tiltedFor_ + dt : 0;
  straightFor_ = straight ? straightFor_ + dt : 0;
  if (tiltedFor_ >= FALL_CONFIRM) fallen_ = true;
  else if (straightFor_ >= STAND_CONFIRM) fallen_ = false;
}

void Balance::update(float dt, const MotionSample& s, bool still, bool standing) {
  if (!started_) {
    for (int i = 0; i < 3; i++) gravity_[i] = s.accel[i];
    started_ = true;
  }

  float turn[3], push[3];
  for (int i = 0; i < 3; i++) turn[i] = s.gyro[i] - bias_[i];
  // Xoay hướng trọng lực theo con quay để biết ngay khi đang ngã, rồi kéo dần về gia tốc đo được
  const float g[3] = {gravity_[0], gravity_[1], gravity_[2]};
  const float step = dt / DEGREES;
  gravity_[0] -= (turn[1] * g[2] - turn[2] * g[1]) * step;
  gravity_[1] -= (turn[2] * g[0] - turn[0] * g[2]) * step;
  gravity_[2] -= (turn[0] * g[1] - turn[1] * g[0]) * step;
  for (int i = 0; i < 3; i++) {
    push[i] = s.accel[i] - gravity_[i];
    gravity_[i] += push[i] * follow(dt, 0.4f);
    // Lọc bớt rung do loa, chỉ giữ chuyển động của cả thân
    slowGyro_[i] += (turn[i] - slowGyro_[i]) * follow(dt, 0.05f);
    slowPush_[i] += (push[i] - slowPush_[i]) * follow(dt, 0.05f);
  }

  const bool strong = length(push) > (still ? SHAKE_PUSH : DANCE_PUSH) || length(turn) > (still ? SHAKE_TURN : DANCE_TURN);
  // Lắc qua lắc lại có lúc đổi chiều nên yếu đi, vì vậy chỉ trừ dần chứ không đếm lại từ đầu
  shake_ = fmaxf(0, fminf(SHAKE_MAX, shake_ + (strong ? dt : -dt / 2)));
  if (shake_ >= SHAKE_CONFIRM) shaken_ = true;
  else if (shake_ == 0) shaken_ = false;

  const bool moving = length(slowGyro_) > MOVED_TURN || length(slowPush_) > MOVED_PUSH;
  moved_ = still ? fmaxf(0, fminf(2 * MOVED_CONFIRM, moved_ + (moving ? dt : -dt / 2))) : 0;
  calmFor_ = still && !moving ? calmFor_ + dt : 0;

  // Tay cầm thì rung qua lại quanh 0, nên trung bình lâu dài vẫn chỉ là phần lệch
  if (still && length(slowGyro_) < BIAS_MAX)
    for (int i = 0; i < 3; i++) bias_[i] += slowGyro_[i] * follow(dt, 3);
  if (!uprightKnown_ && standing && calmFor_ >= LEARN_AFTER && fabsf(gravity_[2]) < UPRIGHT_Z) {
    for (int i = 0; i < 3; i++) upright_[i] = gravity_[i];
    uprightKnown_ = true;
  }
  checkFall(dt);
}

}  // namespace teemo
