#include "Brain.h"

#include <math.h>

namespace teemo {

namespace {
constexpr float TAP_DELAY = 0.12f;    // chờ xem ngón thứ hai có chạm theo không
constexpr float PAT_MAX = 1.0f;
constexpr float MODE_HOLD = 3.0f;
constexpr float DEBOUNCE = 0.02f;
// Theo bản vẽ V2.1, mặt bàn cách cảm biến khoảng 6 cm. Chỉ nhận mức nền quanh đó để không học nhầm.
constexpr float FLOOR_MIN = 40, FLOOR_MAX = 100;
// So với mức nền. Khi nhảy thân nghiêng và nhấc lên làm số đo đổi theo, nên chừa khoảng rộng.
constexpr float NEAR_RATIO = 0.7f, EDGE_RATIO = 2.0f;
constexpr float CONFIRM = 0.15f, CLEAR = 0.3f;  // giây
constexpr float SETTLED = 0.4f;                 // đứng yên chừng này rồi mới học mức nền
constexpr float LIFTED_MAX = 8;  // không thấy bàn lâu hơn thế thì thôi chờ, có khi mặt bàn quá tối
constexpr int MAX_RETREATS = 3;
constexpr float JOINTS_SETTLED = 0.3f;  // khớp dừng chừng này thì thân hết đung đưa
constexpr float EDGE_LOOK = 0.8f;       // dừng ở mép bàn chừng này để biết có phải đang bị nhấc lên không
constexpr float CALM = 0.8f;            // yên chừng này là đã được đặt xuống
constexpr float SOUND_TIME = 1.2f, TAP_WAIT = 0.2f;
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
  if (offGround()) return;  // đặt xuống rồi mới nhảy
  const Move& m = MOVES[move];
  mood_ = m.mood;
  lookX_ = m.look;
  motion_.play(move, m.reps);
  resting_ = false;
}

void Brain::tap(int step) {
  if (mode_ == MODE_DANCE && offGround()) return;  // tay cầm robot dễ chạm nhầm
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
  if (mode_ == MODE_DANCE && !offGround()) {
    random_ = true;
    for (uint8_t i = 0; i < MOVE_COUNT; i++)
      if (MOVES[i].mood == MOOD_STAR) { motion_.play(i, 2); break; }  // lắc người phấn khích
    resting_ = false;
  }
}

void Brain::watch(float dt) {
  still_ = motion_.busy() ? 0 : still_ + dt;
  if (seen_ < 0) {
    near_ = edge_ = false;
    nearFor_ = farFor_ = 0;
    return;
  }
  if (still_ > SETTLED && seen_ >= FLOOR_MIN && seen_ <= FLOOR_MAX) {
    if (floor_ == 0) floor_ = seen_;
    // Chỉ bám theo thay đổi nhỏ, vật chắn không được biến thành mức nền
    else if (seen_ > floor_ * 0.8f && seen_ < floor_ * 1.25f) floor_ += (seen_ - floor_) * dt;
  }
  if (floor_ == 0) return;

  const bool isNear = seen_ < floor_ * NEAR_RATIO, isFar = seen_ > floor_ * EDGE_RATIO;
  nearFor_ = isNear ? nearFor_ + dt : 0;
  farFor_ = isFar ? farFor_ + dt : 0;
  clearFor_ = isNear || isFar ? 0 : clearFor_ + dt;
  if (clearFor_ >= CLEAR) {
    near_ = edge_ = false;
    retreats_ = 0;
  }

  if (farFor_ >= CONFIRM && !edge_) {
    edge_ = true;
    near_ = false;
    // Đang đứng yên mà mất mặt bàn nghĩa là được nhấc lên: ngạc nhiên thôi, đừng đạp chân
    const bool lifted = still_ > 0;
    retreats_ = lifted ? MAX_RETREATS : 0;
    if (feeling_ && lifted) lifted_ = true;
    // Đang nhảy thì chưa rõ là mép bàn hay bị nhấc: dừng lại nghe cảm biến chuyển động rồi mới lùi
    if (feeling_ && !lifted) motion_.stop();
    if (mode_ != MODE_MUSIC && !shaken_ && !fallen_) startle(lifted ? MOOD_SURPRISED : MOOD_SCARED);
  } else if (nearFor_ >= CONFIRM && !near_) {
    near_ = true;
    edge_ = false;
    retreats_ = 0;
    // Tay đang vuốt robot cũng lọt vào tầm nhìn, đừng hoảng vì nó
    if (mode_ != MODE_MUSIC && !touching_ && !offGround() && moodTime_ <= 0) startle(MOOD_SURPRISED);
  }
  if (farFor_ >= LIFTED_MAX) {
    edge_ = false;
    floor_ = farFor_ = 0;
  }
}

void Brain::startle(uint8_t mood) {
  moodTime_ = 1.8f;
  sound_ = mood_ = mood;
  lookX_ = 0;
  if (mode_ == MODE_DANCE && retreats_ < MAX_RETREATS && !offGround() && !(edge_ && feeling_)) retreat();
}

int Brain::takeSound() {
  const int sound = sound_;
  if (sound >= 0) soundFor_ = SOUND_TIME;
  sound_ = -1;
  return sound;
}

void Brain::feel(const MotionSample& sample, bool tapped) {
  sample_ = sample;
  tapped_ |= tapped;
  feeling_ = true;
}

void Brain::feelNothing() {
  if (!feeling_) return;
  feeling_ = tapped_ = uneasy_ = lifted_ = shaken_ = fallen_ = false;
  tapWait_ = 0;
  balance_.reset();
}

void Brain::react(uint8_t mood, float seconds) {
  if (mode_ == MODE_MUSIC) return;
  if (mood_ != mood) sound_ = mood;
  mood_ = mood;
  moodTime_ = seconds;
  lookX_ = 0;
}

void Brain::balance(float dt) {
  soundFor_ = fmaxf(0, soundFor_ - dt);
  untouched_ = touching_ ? 0 : untouched_ + dt;
  if (!feeling_) return;

  const bool still = still_ > JOINTS_SETTLED;
  const bool onFloor = seen_ >= FLOOR_MIN && seen_ <= FLOOR_MAX;
  balance_.update(dt, sample_, still, seen_ < 0 || onFloor);
  const bool wasOff = offGround();

  const bool fell = balance_.fallen() && !fallen_;
  fallen_ = balance_.fallen();
  shaken_ = balance_.shaken();
  // Vẫn thấy mặt bàn đúng chỗ cũ thì chỉ là bị đẩy hoặc bàn rung
  const bool floorInPlace = floor_ > 0 && seen_ > floor_ * 0.85f && seen_ < floor_ * 1.15f;
  uneasy_ = balance_.stirring() && !floorInPlace;
  bool raised = false;
  if (!lifted_ && balance_.moved() && !floorInPlace && untouched_ > 0.5f) raised = lifted_ = true;
  if (lifted_ && !edge_ && balance_.calmFor() >= CALM) lifted_ = false;

  if (offGround()) {
    if (!wasOff || fell) {
      motion_.stop();
      resting_ = true;
    }
    if (edge_) retreats_ = MAX_RETREATS;
  }
  if (shaken_) react(MOOD_DIZZY, 2.5f);
  else if (fallen_) react(MOOD_DEAD, 0.5f);
  else if (raised) react(MOOD_SURPRISED, 1.8f);
  if (wasOff && !offGround()) {
    if (moodTime_ <= 0.5f) react(MOOD_HAPPY, 1.5f);
    wait_ = 1.5f;
  }

  // Gõ nhẹ. Chân đang bước cũng nện xuống bàn, nên chỉ nghe khi các khớp đứng yên.
  if (tapped_ && tapWait_ <= 0 && still && soundFor_ <= 0 && untouched_ > 0.5f) tapWait_ = TAP_WAIT;
  tapped_ = false;
  if (tapWait_ > 0) {
    if (touching_ || offGround()) tapWait_ = 0;
    else if ((tapWait_ -= dt) <= 0 && moodTime_ <= 0) {
      const bool drowsy = mood_ == MOOD_SLEEPY || mood_ == MOOD_ASLEEP || mood_ == MOOD_BORED;
      react(drowsy ? MOOD_HAPPY : MOOD_SURPRISED, 1.8f);
    }
  }
}

void Brain::retreat() {
  retreats_++;
  motion_.play(MOVE_BACKWARD, 2);
  resting_ = false;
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
  if (motion_.busy() || offGround()) return;
  if (edge_) {
    if (feeling_ && still_ < EDGE_LOOK) return;
    // Lùi thêm nếu vẫn thấy mép bàn, hết lượt thì đứng yên chờ
    if (retreats_ < MAX_RETREATS) retreat();
    return;
  }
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
  if ((wait_ -= dt) > 0 || uneasy_) return;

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
  watch(dt);
  balance(dt);
  if (moodTime_ > 0 && (moodTime_ -= dt) <= 0) {
    if (mode_ == MODE_FACE) mood_ = faceMood_;
    else if (lifted_) mood_ = MOOD_CURIOUS;
    else if (motion_.current() >= 0) mood_ = MOVES[motion_.current()].mood;
    else mood_ = MOOD_HAPPY;
  }
  if (mode_ == MODE_DANCE) dance(dt);
  motion_.update(dt);
}

}  // namespace teemo
