#include "Motion.h"

#include <math.h>

namespace teemo {

namespace {
constexpr float OUTRO_MS = 450;
constexpr float SETTLE_MIN = 0.3f;     // giây
constexpr float SETTLE_SPEED = 95;     // độ mỗi giây, tính trung bình

// Tiếp tuyến Fritsch-Carlson: đường cong đi qua đúng mốc, vận tốc liên tục,
// và không bao giờ vọt quá góc của hai mốc kề nhau.
float tangent(float a, float b, float c, float h0, float h1) {
  const float d0 = (b - a) / h0, d1 = (c - b) / h1;
  if (d0 * d1 <= 0) return 0;
  const float w0 = 2 * h1 + h0, w1 = h1 + 2 * h0;
  return (w0 + w1) / (w0 / d0 + w1 / d1);
}
}  // namespace

int Motion::keyCount() const {
  const Move& m = MOVES[move_];
  return m.introCount + m.loopCount * reps_ + 1;
}

// Mốc -1 là điểm xuất phát, mốc cuối cùng là đứng thẳng trở lại.
void Motion::key(int index, float out[JOINT_COUNT], float& ms) const {
  const Move& m = MOVES[move_];
  if (index < 0 || index >= keyCount() - 1) {
    for (int j = 0; j < JOINT_COUNT; j++) out[j] = 0;
    ms = OUTRO_MS;
    return;
  }
  const Key& k = index < m.introCount
                     ? m.intro[index]
                     : m.loop[(index - m.introCount) % m.loopCount];
  ms = k.ms;
  if (m.mirror) {
    out[HIP_L] = -k.angle[HIP_R];
    out[HIP_R] = -k.angle[HIP_L];
    out[ANKLE_L] = k.angle[ANKLE_R];
    out[ANKLE_R] = k.angle[ANKLE_L];
  } else {
    for (int j = 0; j < JOINT_COUNT; j++) out[j] = k.angle[j];
  }
}

void Motion::loadSegment() {
  float before[JOINT_COUNT], after[JOINT_COUNT], msBefore, ms, msAfter;
  key(index_ - 2, before, msBefore);
  key(index_ - 1, p0_, msBefore);
  key(index_, p1_, ms);
  key(index_ + 1, after, msAfter);
  segment_ = ms / 1000;
  const bool first = index_ == 0, last = index_ == keyCount() - 1;
  for (int j = 0; j < JOINT_COUNT; j++) {
    m0_[j] = first ? 0 : tangent(before[j], p0_[j], p1_[j], msBefore / 1000, segment_);
    m1_[j] = last ? 0 : tangent(p0_[j], p1_[j], after[j], segment_, msAfter / 1000);
  }
}

void Motion::play(uint8_t move, uint8_t reps, float rate) {
  if (move >= MOVE_COUNT) return;
  move_ = move;
  reps_ = reps ? reps : 1;
  rate_ = rate;
  if (phase_ == REST) {
    begin();
  } else {
    queued_ = true;
    settle();
  }
}

void Motion::begin() {
  queued_ = false;
  phase_ = PLAYING;
  index_ = 0;
  time_ = 0;
  loadSegment();
}

void Motion::stop() {
  queued_ = false;
  if (phase_ == PLAYING) settle();
}

void Motion::settle() {
  float far = 0;
  for (int j = 0; j < JOINT_COUNT; j++) {
    from_[j] = pos_[j];
    fromVel_[j] = vel_[j];
    far = fmaxf(far, fabsf(pos_[j]));
  }
  settleTime_ = fmaxf(SETTLE_MIN, far / SETTLE_SPEED);
  time_ = 0;
  phase_ = SETTLING;
}

void Motion::update(float dt) {
  if (phase_ == REST) return;

  if (phase_ == SETTLING) {
    time_ += dt;
    if (time_ < settleTime_) {
      // Đa thức bậc 5: khớp vị trí và vận tốc lúc bị ngắt, về 0 với gia tốc 0
      const float s = time_ / settleTime_, r = 1 - s, r3 = r * r * r;
      for (int j = 0; j < JOINT_COUNT; j++) {
        const float x = from_[j], v = fromVel_[j] * settleTime_;
        float next = r3 * (x * (1 + 3 * s + 6 * s * s) + v * s * (1 + 3 * s));
        // Bị ngắt lúc đang lao ra ngoài thì còn trớn vài độ. Nén phần trớn vào khoảng
        // trống còn lại để không chạm giới hạn mà vận tốc vẫn liền mạch.
        const float side = v < 0 ? -1 : 1, extra = (next - x) * side;
        if (extra > 0 && x * side >= 0) {
          const bool hip = j == HIP_L || j == HIP_R;
          const float limit = hip ? HIP_LIMIT : side > 0 ? ANKLE_MAX : -ANKLE_MIN;
          const float room = fmaxf(limit - x * side, 0.01f);
          next = x + side * room * (1 - expf(-extra / room));
        }
        vel_[j] = (next - pos_[j]) / dt;
        pos_[j] = next;
      }
      return;
    }
    for (int j = 0; j < JOINT_COUNT; j++) pos_[j] = vel_[j] = 0;
    phase_ = REST;
    if (queued_) begin();
    return;
  }

  time_ += dt * rate_;
  while (time_ >= segment_) {
    time_ -= segment_;
    if (++index_ >= keyCount()) {
      for (int j = 0; j < JOINT_COUNT; j++) pos_[j] = vel_[j] = 0;
      phase_ = REST;
      return;
    }
    loadSegment();
  }
  const float s = time_ / segment_, s2 = s * s, s3 = s2 * s;
  for (int j = 0; j < JOINT_COUNT; j++) {
    const float next = (2 * s3 - 3 * s2 + 1) * p0_[j] + (s3 - 2 * s2 + s) * segment_ * m0_[j] +
                       (3 * s2 - 2 * s3) * p1_[j] + (s3 - s2) * segment_ * m1_[j];
    vel_[j] = (next - pos_[j]) / dt;
    pos_[j] = next;
  }
}

}  // namespace teemo
