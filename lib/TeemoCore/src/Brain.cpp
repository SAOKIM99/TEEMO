#include "Brain.h"

namespace teemo {

namespace {
constexpr float TAP_DELAY = 0.12f;    // chờ xem ngón thứ hai có chạm theo không
constexpr float PAT_MAX = 1.0f;
constexpr float MODE_HOLD = 3.0f;
constexpr float DEBOUNCE = 0.02f;
// Cảm biến nằm thấp và nhìn thấy mặt bàn từ khoảng 18 cm, nên cả hai mức phải nhỏ hơn thế
constexpr int NEAR_MM = 110, CLEAR_MM = 160;
constexpr uint8_t MOVE_FORWARD = 0, MOVE_BACKWARD = 1;
const uint8_t IDLE_MOODS[] = {MOOD_NORMAL, MOOD_NORMAL, MOOD_HAPPY, MOOD_CURIOUS, MOOD_BORED,
                              MOOD_SLEEPY, MOOD_WINK, MOOD_SUSPICIOUS, MOOD_SHY};
}  // namespace

uint32_t Brain::next(uint32_t range) {
  seed_ ^= seed_ << 13;
  seed_ ^= seed_ >> 17;
  seed_ ^= seed_ << 5;
  return (seed_ >> 4) % range;
}
float Brain::between(float lo, float hi) { return lo + (hi - lo) * next(1000) / 1000.0f; }

void Brain::begin(uint32_t seed) {
  seed_ = seed ? seed : 1;
  // Vừa bật: ngái ngủ hơn một giây rồi mới bắt đầu diễn
  mood_ = MOOD_SLEEPY;
  wait_ = 1.6f;
  resting_ = true;
}

void Brain::setMode(uint8_t mode) {
  mode_ = mode % MODE_COUNT;
  moodTime_ = 0;
  lookX_ = 0;
  motion_.stop();
  if (mode_ == MODE_DANCE) {
    random_ = true;
    resting_ = true;
    wait_ = 0.8f;
    mood_ = MOOD_NORMAL;
  } else {
    mood_ = mode_ == MODE_FACE ? faceMood_ : (uint8_t)MOOD_HAPPY;
  }
  sound_ = mood_;
}

void Brain::setFace(uint8_t mood) {
  if (mood < MOOD_COUNT) sound_ = mood_ = faceMood_ = mood;
}

void Brain::choose(int move) {
  moodTime_ = 0;
  random_ = move < 0 || move >= MOVE_COUNT;
  if (random_) {
    motion_.stop();
    resting_ = true;
    wait_ = 0.4f;
    return;
  }
  selected_ = move;
  const Move& m = MOVES[move];
  mood_ = m.mood;
  lookX_ = m.look;
  motion_.play(move, m.reps);
  resting_ = false;
}

void Brain::tap(int step) {
  if (mode_ == MODE_DANCE) {
    // Đang tự diễn thì chạm phải vào động tác đầu, chạm trái vào động tác cuối
    if (random_) choose(step > 0 ? 0 : MOVE_COUNT - 1);
    else choose(selected_ + step);  // qua hai đầu danh sách thì về ngẫu nhiên
    sound_ = mood_;
  } else if (mode_ == MODE_FACE) {
    setFace((faceMood_ + step + MOOD_COUNT) % MOOD_COUNT);
  }
}

void Brain::pat() {
  if (mode_ == MODE_MUSIC) return;
  moodTime_ = 2.6f;
  sound_ = mood_ = MOOD_LOVE;
  lookX_ = 0;
  if (mode_ == MODE_DANCE) {
    random_ = true;
    for (uint8_t i = 0; i < MOVE_COUNT; i++)
      if (MOVES[i].mood == MOOD_STAR) { motion_.play(i, 2); break; }  // lắc người phấn khích
    resting_ = false;
  }
}

void Brain::see(int mm) {
  if (mm < 0 || mm > CLEAR_MM) near_ = false;
  if (near_ || mm < 0 || mm > NEAR_MM) return;
  near_ = true;
  // Tay đang vuốt robot cũng lọt vào tầm nhìn, đừng hoảng vì nó
  if (mode_ != MODE_MUSIC && !touching_ && moodTime_ <= 0) startle();
}

void Brain::startle() {
  moodTime_ = 1.8f;
  sound_ = mood_ = MOOD_SURPRISED;
  lookX_ = 0;
  if (mode_ == MODE_DANCE) {
    motion_.play(MOVE_BACKWARD, 2);
    resting_ = false;
  }
}

void Brain::touch(float dt, bool left, bool right) {
  if (!left && !right) {
    if (touching_ && !handled_ && held_ >= DEBOUNCE) {
      if (!sawBoth_) tap(side_);
      else if (held_ < PAT_MAX) pat();
    }
    touching_ = sawBoth_ = handled_ = false;
    held_ = bothHeld_ = 0;
    return;
  }
  touching_ = true;
  held_ += dt;
  if (left && right) {
    sawBoth_ = true;
    bothHeld_ += dt;
    if (bothHeld_ >= MODE_HOLD) {
      setMode(mode_ + 1);
      handled_ = true;
      bothHeld_ = -1e9f;  // phải nhả tay mới đổi tiếp được
    }
  } else {
    if (bothHeld_ > 0) bothHeld_ = 0;
    side_ = right ? 1 : -1;
    if (!sawBoth_ && !handled_ && held_ >= TAP_DELAY) {
      tap(side_);
      handled_ = true;
    }
  }
}

void Brain::dance(float dt) {
  if (motion_.busy()) return;
  if (!resting_) {
    // Vừa xong một động tác: nghỉ một nhịp, đôi khi đổi nét mặt
    resting_ = true;
    lookX_ = 0;
    if (random_) {
      wait_ = between(0.5f, 2.2f);
      if (moodTime_ <= 0 && wait_ > 1) mood_ = IDLE_MOODS[next(sizeof(IDLE_MOODS))];
    } else {
      wait_ = 0.6f;
    }
    return;
  }
  if ((wait_ -= dt) > 0) return;

  if (!random_) {
    choose(selected_);
    return;
  }
  // Tránh lặp lại 6 động tác gần nhất
  uint8_t move;
  bool repeated;
  do {
    move = next(MOVE_COUNT);
    repeated = near_ && move == MOVE_FORWARD;  // đừng đâm vào vật trước mặt
    for (uint8_t r : recent_) repeated |= r == move;
  } while (repeated);
  for (int i = 5; i > 0; i--) recent_[i] = recent_[i - 1];
  recent_[0] = move;

  const Move& m = MOVES[move];
  int reps = m.reps;
  if (reps > 1) reps += (int)next(3) - 1;
  if (moodTime_ <= 0) {
    mood_ = m.mood;
    if (next(3) == 0) sound_ = mood_;  // thỉnh thoảng mới kêu, kêu mãi sẽ ồn
  }
  lookX_ = m.look;
  motion_.play(move, reps, between(0.88f, 1.12f));
  resting_ = false;
}

void Brain::update(float dt, bool left, bool right) {
  touch(dt, left, right);
  if (moodTime_ > 0 && (moodTime_ -= dt) <= 0) {
    if (mode_ == MODE_FACE) mood_ = faceMood_;
    else if (motion_.current() >= 0) mood_ = MOVES[motion_.current()].mood;
    else mood_ = MOOD_HAPPY;
  }
  if (mode_ == MODE_DANCE) dance(dt);
  motion_.update(dt);
}

}  // namespace teemo
