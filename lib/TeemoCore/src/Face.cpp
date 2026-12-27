#include "Face.h"

#include <math.h>
#include <string.h>

namespace teemo {

namespace {

constexpr float PI_F = 3.14159265f;
// Phần cao dư ra vì màn thật vuông hơn khung 160x128 một chút, chia đều trên dưới
constexpr float MARGIN_Y = (SCREEN_H - VIEW_H * SCALE) / 2;
constexpr float EYE_X = 40, EYE_Y = 60, EYE_W = 50, EYE_H = 56, EYE_R = 16;
// Màu mắt cơ bản. Đổi ba số này để đổi tông cả khuôn mặt.
constexpr float BASE[3] = {40, 255, 100};

float clamp(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
float mix(float a, float b, float t) { return a + (b - a) * t; }
float smooth(float t) { t = clamp(t, 0, 1); return t * t * (3 - 2 * t); }
// Phủ khử răng cưa: 1 ở trong, 0 ở ngoài, chuyển dần trong một điểm ảnh thật
float cover(float distance) { return clamp(0.5f - distance * SCALE, 0, 1); }

float boxDistance(float u, float v, float hw, float hh, float r) {
  r = fminf(r, fminf(hw, hh));
  const float qx = fabsf(u) - hw + r, qy = fabsf(v) - hh + r;
  const float ax = fmaxf(qx, 0), ay = fmaxf(qy, 0);
  return sqrtf(ax * ax + ay * ay) + fminf(fmaxf(qx, qy), 0) - r;
}

float segmentDistance(float px, float py, float x0, float y0, float x1, float y1) {
  const float dx = x1 - x0, dy = y1 - y0, ex = px - x0, ey = py - y0;
  const float len = dx * dx + dy * dy;
  const float t = len > 0 ? clamp((ex * dx + ey * dy) / len, 0, 1) : 0;
  const float qx = ex - dx * t, qy = ey - dy * t;
  return sqrtf(qx * qx + qy * qy);
}

// Nét parabol rộng 2*hw, cao "curve" ở giữa, chia thành đoạn thẳng để độ dày luôn đều
struct Arc {
  static constexpr int PARTS = 8;
  float x[PARTS + 1], y[PARTS + 1];
  Arc(float hw, float curve) {
    for (int i = 0; i <= PARTS; i++) {
      const float t = 2.0f * i / PARTS - 1;
      x[i] = t * hw;
      y[i] = curve * (1 - t * t);
    }
  }
  float distance(float u, float v) const {
    float best = 1e9f;
    for (int i = 0; i < PARTS; i++) best = fminf(best, segmentDistance(u, v, x[i], y[i], x[i + 1], y[i + 1]));
    return best;
  }
};

// Giao của hai hình với góc giao được bo tròn, nhờ vậy mí mắt không có cạnh sắc
float softMax(float a, float b, float k) {
  const float h = fmaxf(k - fabsf(a - b), 0) / k;
  return fmaxf(a, b) + h * h * k * 0.25f;
}

float heartDistance(float u, float v, float size) {
  float x = fabsf(u) / size, y = 0.55f - v / size;
  float d;
  if (x + y > 1) {
    const float ex = x - 0.25f, ey = y - 0.75f;
    d = sqrtf(ex * ex + ey * ey) - 0.35355f;
  } else {
    const float a = x * x + (y - 1) * (y - 1), m = 0.5f * fmaxf(x + y, 0);
    const float b = (x - m) * (x - m) + (y - m) * (y - m);
    d = sqrtf(fminf(a, b)) * (x > y ? 1 : -1);
  }
  return d * size;
}

float starDistance(float u, float v, float r) {
  // Gập về một cánh rồi đo tới cạnh cánh sao
  const float sector = PI_F / 5;
  float a = atan2f(u, -v);
  a = fabsf(a - 2 * sector * roundf(a / (2 * sector)));
  const float len = sqrtf(u * u + v * v), px = len * sinf(a), py = len * cosf(a);
  const float ix = 0.5f * r * 0.5878f, iy = 0.5f * r * 0.8090f;  // đỉnh lõm
  const float ex = ix, ey = iy - r, l = sqrtf(ex * ex + ey * ey);
  return (px * -ey + (py - r) * ex) / l - 1.5f;
}

struct MoodSpec {
  const char* name;
  FacePose pose;
  uint8_t shape[2];
  uint8_t extra;
  float gaze;     // biên độ liếc mắt
  bool blinks;
};

MoodSpec specs[MOOD_COUNT];
bool specsReady = false;

void tint(FacePose& p, float r, float g, float b) { p.red = r; p.green = g; p.blue = b; }
void lids(FacePose& p, float in, float out) {
  for (auto& e : p.eye) { e.lidIn = in; e.lidOut = out; }
}
void sizes(FacePose& p, float w, float h, float r) {
  for (auto& e : p.eye) { e.w = w; e.h = h; e.r = r; }
}
void both(MoodSpec& s, uint8_t shape) { s.shape[0] = s.shape[1] = shape; }
void mouth(FacePose& p, float y, float w, float curve, float open = 0, float thick = 3) {
  p.mouthY = y; p.mouthW = w; p.mouthCurve = curve; p.mouthOpen = open; p.mouthThick = thick;
}

void buildSpecs() {
  MoodSpec base = {};
  for (int i = 0; i < 2; i++)
    base.pose.eye[i] = {i ? VIEW_W - EYE_X : EYE_X, EYE_Y, EYE_W, EYE_H, EYE_R, 0, 0, 0, 12};
  mouth(base.pose, 108, 0, 0);
  tint(base.pose, BASE[0], BASE[1], BASE[2]);
  base.gaze = 1;
  base.blinks = true;
  for (auto& s : specs) s = base;

  MoodSpec* s = &specs[MOOD_NORMAL];
  s->name = "Bình thường";

  s = &specs[MOOD_HAPPY];
  s->name = "Vui";
  for (auto& e : s->pose.eye) e.cheek = 0.52f;
  mouth(s->pose, 100, 26, 7);
  s->gaze = 0.6f;

  s = &specs[MOOD_ANGRY];
  s->name = "Giận";
  lids(s->pose, 0.48f, 0.06f);
  sizes(s->pose, 52, 52, 13);
  tint(s->pose, 255, 120, 20);
  mouth(s->pose, 108, 22, -5);
  s->gaze = 0.4f;

  s = &specs[MOOD_LAUGH];
  s->name = "Cười lớn";
  both(*s, EYE_SQUEEZE);
  sizes(s->pose, 40, 38, 8);
  for (auto& e : s->pose.eye) e.y = 48;
  mouth(s->pose, 86, 48, 0, 26);
  s->gaze = 0;
  s->blinks = false;

  s = &specs[MOOD_BLANK];
  s->name = "Vô cảm";
  sizes(s->pose, 48, 11, 5);
  for (auto& e : s->pose.eye) e.y = 52;
  mouth(s->pose, 98, 58, 0, 0, 4);
  s->gaze = 0.3f;

  s = &specs[MOOD_SURPRISED];
  s->name = "Ngạc nhiên";
  sizes(s->pose, 54, 62, 27);
  for (auto& e : s->pose.eye) e.y = 54;
  s->pose.eye[0].x = 36;
  s->pose.eye[1].x = 118;
  mouth(s->pose, 100, 15, 0, 16);
  s->extra = EXTRA_ALERT;
  s->gaze = 0.2f;

  s = &specs[MOOD_SUSPICIOUS];
  s->name = "Nghi ngờ";
  s->pose.eye[0].lidIn = 0.5f;
  s->pose.eye[0].lidOut = 0.42f;
  s->pose.eye[0].cheek = 0.16f;
  s->pose.eye[1].lidIn = 0.22f;
  s->pose.eye[1].lidOut = 0.05f;
  s->pose.eye[1].y = EYE_Y - 4;
  mouth(s->pose, 106, 24, -3);
  s->pose.roll = -0.05f;
  s->gaze = 1.4f;

  s = &specs[MOOD_DEAD];
  s->name = "Đơ người";
  both(*s, EYE_CROSS);
  sizes(s->pose, 44, 44, 9);
  tint(s->pose, 255, 70, 60);
  mouth(s->pose, 106, 34, 0);
  s->gaze = 0;
  s->blinks = false;

  s = &specs[MOOD_YESNO];
  s->name = "Đúng / sai";
  s->shape[0] = EYE_RING;
  s->shape[1] = EYE_CROSS;
  sizes(s->pose, 52, 52, 10);
  for (auto& e : s->pose.eye) e.y = 64;
  s->gaze = 0;
  s->blinks = false;

  s = &specs[MOOD_JOY];
  s->name = "Hớn hở";
  both(*s, EYE_ARC);
  sizes(s->pose, 44, 40, 11);
  for (auto& e : s->pose.eye) { e.curve = -26; e.y = 66; }
  mouth(s->pose, 90, 34, 0, 15);
  s->pose.blush = 0.55f;
  s->gaze = 0.25f;
  s->blinks = false;

  s = &specs[MOOD_SMUG];
  s->name = "Đắc ý";
  lids(s->pose, 0.4f, 0.4f);
  for (auto& e : s->pose.eye) e.cheek = 0.2f;
  mouth(s->pose, 102, 28, 6);
  s->pose.roll = 0.07f;
  s->gaze = 0.8f;

  s = &specs[MOOD_WINK];
  s->name = "Nháy mắt";
  s->shape[1] = EYE_ARC;
  s->pose.eye[1].w = 42;
  s->pose.eye[1].curve = -14;
  s->pose.eye[1].r = 11;
  s->pose.eye[1].y = 66;
  s->pose.eye[0].cheek = 0.2f;
  mouth(s->pose, 100, 28, 8);
  s->pose.roll = 0.09f;
  s->gaze = 0.2f;
  s->blinks = false;

  s = &specs[MOOD_CURIOUS];
  s->name = "Tò mò";
  s->pose.eye[0].w = 44;
  s->pose.eye[0].h = 48;
  s->pose.eye[1].w = 56;
  s->pose.eye[1].h = 64;
  s->pose.eye[1].r = 20;
  s->pose.roll = -0.13f;
  s->extra = EXTRA_QUESTION;
  s->gaze = 1.5f;

  s = &specs[MOOD_FOCUSED];
  s->name = "Tập trung";
  lids(s->pose, 0.34f, 0.24f);
  for (auto& e : s->pose.eye) e.cheek = 0.24f;
  s->gaze = 0.3f;

  s = &specs[MOOD_BORED];
  s->name = "Chán";
  lids(s->pose, 0.5f, 0.5f);
  for (auto& e : s->pose.eye) e.y = EYE_Y - 4;
  mouth(s->pose, 100, 20, 0);
  s->gaze = 1.8f;

  s = &specs[MOOD_SLEEPY];
  s->name = "Buồn ngủ";
  lids(s->pose, 0.56f, 0.68f);
  mouth(s->pose, 104, 12, 0, 8);
  s->gaze = 0.4f;

  s = &specs[MOOD_ASLEEP];
  s->name = "Ngủ";
  both(*s, EYE_ARC);
  sizes(s->pose, 42, 30, 8);
  for (auto& e : s->pose.eye) { e.curve = 11; e.y = 66; }
  tint(s->pose, 90, 170, 255);
  s->extra = EXTRA_SLEEP;
  s->gaze = 0;
  s->blinks = false;

  s = &specs[MOOD_SAD];
  s->name = "Buồn";
  lids(s->pose, 0.08f, 0.5f);
  sizes(s->pose, 46, 52, 16);
  for (auto& e : s->pose.eye) e.y = EYE_Y + 3;
  tint(s->pose, 70, 170, 255);
  mouth(s->pose, 110, 24, -7);
  s->gaze = 0.5f;

  s = &specs[MOOD_CRY];
  s->name = "Khóc";
  lids(s->pose, 0.1f, 0.56f);
  sizes(s->pose, 48, 50, 16);
  for (auto& e : s->pose.eye) { e.y = 50; e.cheek = 0.12f; }
  tint(s->pose, 70, 170, 255);
  mouth(s->pose, 102, 26, -8, 0, 4);
  s->extra = EXTRA_TEARS;
  s->gaze = 0.2f;

  s = &specs[MOOD_SCARED];
  s->name = "Sợ";
  sizes(s->pose, 36, 42, 18);
  lids(s->pose, 0, 0.14f);
  s->pose.eye[0].x = 46;
  s->pose.eye[1].x = 114;
  tint(s->pose, 190, 235, 255);
  mouth(s->pose, 104, 26, -4);
  s->extra = EXTRA_SWEAT;
  s->gaze = 1.2f;

  s = &specs[MOOD_SHY];
  s->name = "E thẹn";
  sizes(s->pose, 42, 42, 16);
  lids(s->pose, 0.1f, 0.26f);
  for (auto& e : s->pose.eye) e.cheek = 0.14f;
  mouth(s->pose, 100, 13, 5);
  s->pose.blush = 1;
  s->pose.roll = 0.08f;
  s->gaze = 1.2f;

  s = &specs[MOOD_LOVE];
  s->name = "Yêu";
  both(*s, EYE_HEART);
  sizes(s->pose, 52, 52, 10);
  tint(s->pose, 255, 70, 120);
  mouth(s->pose, 102, 26, 8);
  s->gaze = 0;
  s->blinks = false;

  s = &specs[MOOD_STAR];
  s->name = "Mắt sao";
  both(*s, EYE_STAR);
  sizes(s->pose, 56, 56, 10);
  tint(s->pose, 255, 205, 40);
  mouth(s->pose, 93, 32, 0, 16);
  s->gaze = 0;
  s->blinks = false;

  s = &specs[MOOD_DIZZY];
  s->name = "Chóng mặt";
  both(*s, EYE_SPIRAL);
  sizes(s->pose, 52, 52, 10);
  mouth(s->pose, 106, 28, -3);
  s->gaze = 0;
  s->blinks = false;

  s = &specs[MOOD_FURIOUS];
  s->name = "Nổi điên";
  lids(s->pose, 0.62f, 0.12f);
  sizes(s->pose, 58, 54, 9);
  for (auto& e : s->pose.eye) e.cheek = 0.14f;
  tint(s->pose, 255, 40, 30);
  mouth(s->pose, 106, 40, -6, 0, 5);
  s->gaze = 0.15f;
  s->blinks = false;
  specsReady = true;
}

constexpr int FLOATS = sizeof(FacePose) / sizeof(float);

}  // namespace

Face::Face() {
  if (!specsReady) buildSpecs();
  applyMood(MOOD_NORMAL);
  now_ = target_;
  memset(&speed_, 0, sizeof(speed_));
  shape_[0] = nextShape_[0];
  shape_[1] = nextShape_[1];
}

const char* Face::moodName(uint8_t mood) {
  if (!specsReady) buildSpecs();
  return mood < MOOD_COUNT ? specs[mood].name : "";
}

float Face::random(float lo, float hi) {
  seed_ ^= seed_ << 13;
  seed_ ^= seed_ >> 17;
  seed_ ^= seed_ << 5;
  return lo + (hi - lo) * (seed_ >> 8) / 16777216.0f;
}

void Face::setMood(uint8_t mood) {
  if (mood >= MOOD_COUNT || mood == mood_) return;
  mood_ = mood;
  // Đổi hình dạng mắt thì đổi lúc mắt đang nhắm, còn lại cứ để lò xo kéo sang
  const MoodSpec& s = specs[mood];
  if (s.shape[0] == shape_[0] && s.shape[1] == shape_[1]) applyMood(mood);
  else blinkTime_ = 0;
}

void Face::applyMood(uint8_t mood) {
  const MoodSpec& s = specs[mood];
  target_ = s.pose;
  nextShape_[0] = s.shape[0];
  nextShape_[1] = s.shape[1];
  extra_ = s.extra;
  blinks_ = s.blinks;
  shown_ = mood;
  moodTime_ = 0;
  gazeToX_ = gazeToY_ = 0;
  nextGaze_ = random(0.6f, 1.6f);
  nextBlink_ = random(1.5f, 4);
}

void Face::setBars(const float* bars) {
  for (int i = 0; i < BAR_COUNT; i++) bars_[i] = clamp(bars[i], 0, 1);
}

void Face::update(float dt) {
  dt = fminf(dt, 0.05f);
  time_ += dt;
  moodTime_ += dt;

  // Chớp mắt: khép 80 ms, giữ 35 ms, mở 150 ms
  if (blinkTime_ >= 0) {
    blinkTime_ += dt;
    if (blinkTime_ < 0.08f) {
      open_ = fminf(open_, 1 - smooth(blinkTime_ / 0.08f));
    } else if (blinkTime_ < 0.115f) {
      open_ = 0;
    } else {
      if (shown_ != mood_) {
        applyMood(mood_);
        // Hình mới hiện ra đúng chỗ, không trượt từ hình cũ
        for (int i = 0; i < 2; i++)
          if (shape_[i] != nextShape_[i]) now_.eye[i] = target_.eye[i];
        shape_[0] = nextShape_[0];
        shape_[1] = nextShape_[1];
      }
      open_ = smooth((blinkTime_ - 0.115f) / 0.15f);
      if (blinkTime_ > 0.265f) {
        open_ = 1;
        blinkTime_ = -1;
        nextBlink_ = random(0, 1) < 0.18f ? 0.12f : random(2, 6);
      }
    }
  } else if (blinks_ && (nextBlink_ -= dt) < 0) {
    blinkTime_ = 0;
  }

  // Lò xo hơi thiếu cản cho mọi tham số, chia nhỏ bước để luôn ổn định
  const int steps = dt > 0.012f ? 4 : 1;
  const float h = dt / steps, stiffness = 230, damping = 23;
  float* n = reinterpret_cast<float*>(&now_);
  float* v = reinterpret_cast<float*>(&speed_);
  const float* t = reinterpret_cast<const float*>(&target_);
  for (int k = 0; k < steps; k++)
    for (int i = 0; i < FLOATS; i++) {
      v[i] += ((t[i] - n[i]) * stiffness - v[i] * damping) * h;
      n[i] += v[i] * h;
    }

  // Liếc mắt: nhảy nhanh tới điểm mới rồi dừng, giống mắt thật
  if ((nextGaze_ -= dt) < 0) {
    const float g = specs[shown_].gaze;
    const bool center = random(0, 1) < 0.4f;
    gazeToX_ = center ? 0 : random(-9, 9) * g;
    gazeToY_ = center ? 0 : random(-5, 5) * g;
    if (shown_ == MOOD_SHY) { gazeToX_ = random(3, 11); gazeToY_ = random(4, 8); }
    nextGaze_ = random(0.7f, 3.2f);
  }
  const float follow = 1 - expf(-dt * 22);
  gazeX_ += (clamp(gazeToX_ + lookX_ * 10, -11, 11) - gazeX_) * follow;
  gazeY_ += (clamp(gazeToY_ + lookY_ * 8, -9, 9) - gazeY_) * follow;

  // Chuyển động riêng của từng nét mặt
  offsetX_ = 0;
  offsetY_ = sinf(time_ * 1.9f) * 0.9f;  // nhịp thở
  pulse_ = 1;
  switch (shown_) {
    case MOOD_LAUGH: offsetY_ = fabsf(sinf(time_ * 11)) * -5; break;
    case MOOD_JOY: offsetY_ = fabsf(sinf(time_ * 6)) * -4; break;
    case MOOD_SCARED: offsetX_ = sinf(time_ * 47) * 1.3f; break;
    case MOOD_FURIOUS: offsetX_ = sinf(time_ * 55) * 1.6f; break;
    case MOOD_LOVE: {
      const float beat = fmodf(time_, 0.9f);
      pulse_ = 0.94f + 0.14f * (expf(-beat * 9) + 0.6f * (beat > 0.2f ? expf(-(beat - 0.2f) * 9) : 0));
      break;
    }
    case MOOD_STAR: pulse_ = 1 + 0.07f * sinf(time_ * 7); break;
    case MOOD_ASLEEP: offsetY_ = sinf(time_ * 1.4f) * 3; break;
    case MOOD_SLEEPY: {
      // Mí mắt sụp dần rồi giật mình mở ra
      const float p = fmodf(moodTime_, 4.2f) / 4.2f;
      const float droop = p < 0.85f ? smooth(p / 0.85f) * 0.26f : 0.26f * (1 - smooth((p - 0.85f) / 0.08f));
      for (int i = 0; i < 2; i++) {
        target_.eye[i].lidIn = specs[MOOD_SLEEPY].pose.eye[i].lidIn + droop;
        target_.eye[i].lidOut = specs[MOOD_SLEEPY].pose.eye[i].lidOut + droop;
      }
      break;
    }
    default: break;
  }

  musicMix_ += ((music_ ? 1 : 0) - musicMix_) * (1 - expf(-dt * 8));
  for (int i = 0; i < BAR_COUNT; i++)
    peaks_[i] = fmaxf(bars_[i], peaks_[i] - dt * 0.55f);
}

template <typename Coverage>
void Face::paint(float x0, float y0, float x1, float y1, float red, float green, float blue, Coverage coverage) {
  const int left = fmaxf(x0 * SCALE, 0), right = fminf(x1 * SCALE, SCREEN_W - 1);
  const int top = fmaxf(y0 * SCALE + MARGIN_Y, bandTop_);
  const int bottom = fminf(y1 * SCALE + MARGIN_Y, bandTop_ + bandRows_ - 1);
  for (int y = top; y <= bottom; y++) {
    uint16_t* row = band_ + (y - bandTop_) * SCREEN_W;
    const float py = (y + 0.5f - MARGIN_Y) / SCALE;
    for (int x = left; x <= right; x++) {
      const float a = coverage((x + 0.5f) / SCALE, py);
      if (a <= 0.004f) continue;
      float r = red, g = green, b = blue;
      const uint16_t old = row[x];
      if (a < 0.996f) {
        const float k = 1 - a;
        r = r * a + ((old >> 11) << 3) * k;
        g = g * a + ((old >> 5 & 63) << 2) * k;
        b = b * a + ((old & 31) << 3) * k;
      }
      row[x] = ((int)r >> 3) << 11 | ((int)g >> 2) << 5 | (int)b >> 3;
    }
  }
}

void Face::capsule(float x0, float y0, float x1, float y1, float r, float alpha) {
  paint(fminf(x0, x1) - r - 1, fminf(y0, y1) - r - 1, fmaxf(x0, x1) + r + 1, fmaxf(y0, y1) + r + 1,
        clamp(now_.red, 0, 255), clamp(now_.green, 0, 255), clamp(now_.blue, 0, 255),
        [=](float x, float y) { return alpha * cover(segmentDistance(x, y, x0, y0, x1, y1) - r); });
}

void Face::disc(float x, float y, float rx, float ry, float alpha) {
  paint(x - rx - 1, y - ry - 1, x + rx + 1, y + ry + 1, 255, 90, 130, [=](float px, float py) {
    const float u = (px - x) / rx, v = (py - y) / ry;
    return alpha * clamp((1 - sqrtf(u * u + v * v)) * 2.2f, 0, 1);
  });
}

void Face::drawEye(int side) {
  const EyePose& e = now_.eye[side];
  const uint8_t shape = shape_[side];
  const float dir = side ? 1 : -1;  // phía ngoài của mắt này
  const float shrink = mix(1, 0.62f, musicMix_);

  // Mắt ở phía đang nhìn tới to hơn một chút, tạo cảm giác quay đầu
  const float turn = 1 + dir * gazeX_ * 0.007f;
  const float open = clamp(open_, 0, 1);
  const float scale = shrink * turn * pulse_;
  const float hw = fmaxf(e.w * 0.5f * scale * (1 + 0.1f * (1 - open)), 1);
  const float hh = fmaxf(e.h * 0.5f * scale * open, 1.6f);

  const float roll = now_.roll, c = cosf(roll), s = sinf(roll);
  float cx = e.x + gazeX_ + offsetX_ - VIEW_W * 0.5f, cy = e.y + gazeY_ + offsetY_ - EYE_Y;
  cx *= mix(1, 0.8f, musicMix_);
  const float ox = VIEW_W * 0.5f + cx * c - cy * s;
  const float oy = mix(EYE_Y, 36, musicMix_) + cx * s + cy * c;

  const float lidIn = clamp(e.lidIn, 0, 1), lidOut = clamp(e.lidOut, 0, 1);
  const float lidMid = -hh + hh * (lidIn + lidOut), lidSlope = hh * (lidOut - lidIn) / hw * dir;
  const float lidNorm = 1 / sqrtf(1 + lidSlope * lidSlope);
  const bool hasLid = lidIn > 0.01f || lidOut > 0.01f, hasCheek = e.cheek > 0.01f;
  const float cheekR = hw * 1.25f, cheekY = hh - clamp(e.cheek, 0, 1) * 2 * hh + cheekR;
  const float radius = e.r * scale, curve = e.curve * scale * open, spin = time_ * 5;
  const Arc arc(fmaxf(hw - 4, 1), curve);
  const float soft = fminf(9 * scale, hh);
  const float reach = fmaxf(hw, hh) * 1.12f + fabsf(curve) * 0.5f + 3;

  // Mắt hộp là hình hay gặp nhất, bó sát khung vẽ để đỡ phải tính các điểm chắc chắn trống
  const bool box = shape == EYE_BOX;
  const float rx = box ? hw * fabsf(c) + hh * fabsf(s) + 1 : reach, ry = box ? hw * fabsf(s) + hh * fabsf(c) + 1 : reach;

  paint(ox - rx, oy - ry, ox + rx, oy + ry,
        clamp(now_.red, 0, 255), clamp(now_.green, 0, 255), clamp(now_.blue, 0, 255),
        [&](float px, float py) -> float {
          const float dx = px - ox, dy = py - oy;
          const float u = dx * c + dy * s, v = dy * c - dx * s;
          switch (shape) {
            case EYE_ARC: return cover(arc.distance(u, v) - radius * 0.45f);
            case EYE_HEART: return cover(heartDistance(u, v / fmaxf(open, 0.08f), hw * 1.75f));
            case EYE_STAR: return cover(starDistance(u, v / fmaxf(open, 0.08f), hw));
            case EYE_CROSS: {
              const float k = 5 * scale, a = hw - k, b = fmaxf(hh - k, 0);
              return cover(segmentDistance(fabsf(u), fabsf(v), 0, 0, a, b) - k);
            }
            case EYE_SQUEEZE: {  // > <
              const float k = 4 * scale, a = hw - k, b = fmaxf(hh - k, 0);
              return cover(segmentDistance(u * dir, fabsf(v), -a, 0, a, b) - k);
            }
            case EYE_RING: {
              const float ev = v / fmaxf(open, 0.08f), k = 5.5f * scale;
              return cover(fabsf(sqrtf(u * u + ev * ev) - hw + k) - k);
            }
            case EYE_SPIRAL: {
              const float ev = v / fmaxf(open, 0.08f), r = sqrtf(u * u + ev * ev);
              if (r > hw + 1) return 0;
              const float pitch = 11 * scale;
              float p = r / pitch - (atan2f(ev, u) * dir + spin) / (2 * PI_F);
              p -= floorf(p);
              return fminf(cover(fabsf(p - 0.5f) * pitch - 2.6f * scale), cover(r - hw));
            }
            default: break;
          }
          float d = boxDistance(u, v, hw, hh, radius);
          if (d > 0.5f) return 0;
          if (hasLid) d = softMax(d, (v - lidMid - lidSlope * u) * -lidNorm, soft);
          if (hasCheek) {
            const float ev = v - cheekY;
            d = softMax(d, cheekR - sqrtf(u * u * 0.8f + ev * ev), soft * 0.5f);
          }
          return cover(d);
        });
}

void Face::drawMouth() {
  const float fade = 1 - musicMix_, hw = now_.mouthW * 0.5f;
  if (hw < 2 || fade < 0.05f) return;
  const float curve = now_.mouthCurve, open = fmaxf(now_.mouthOpen, 0), k = now_.mouthThick * 0.5f;
  const float x = VIEW_W * 0.5f + gazeX_ * 0.5f + offsetX_, y = now_.mouthY + gazeY_ * 0.4f + offsetY_ * 0.6f;
  if (open > 1 && hw < 9) {  // miệng nhỏ hé tròn
    paint(x - hw - 2, y - 2, x + hw + 2, y + open + 2,
          clamp(now_.red, 0, 255), clamp(now_.green, 0, 255), clamp(now_.blue, 0, 255),
          [&](float px, float py) {
            return fade * cover(boxDistance(px - x, py - y - open * 0.5f, hw, open * 0.5f, hw));
          });
    return;
  }
  const Arc arc(hw, curve);
  paint(x - hw - 4, y - fabsf(curve) - 4, x + hw + 4, y + fabsf(curve) + open + 5,
        clamp(now_.red, 0, 255), clamp(now_.green, 0, 255), clamp(now_.blue, 0, 255),
        [&](float px, float py) {
          const float u = px - x, v = py - y;
          float a = cover(arc.distance(u, v) - k);
          if (open > 1 && fabsf(u) < hw) {
            // Miệng mở: tô kín giữa mép trên và đường cong dưới
            const float t = u / hw, bottom = open * sqrtf(1 - t * t);
            a = fmaxf(a, fminf(cover(-v), cover(v - bottom)));
          }
          return a * fade;
        });
}

void Face::drawExtras() {
  const float fade = (1 - musicMix_) * smooth(moodTime_ / 0.25f);
  if (fade < 0.05f) return;
  const float blush = clamp(now_.blush, 0, 1) * fade;
  if (blush > 0.03f) {
    disc(18 + gazeX_ * 0.6f, 98, 14, 8, blush * 0.75f);
    disc(VIEW_W - 18 + gazeX_ * 0.6f, 98, 14, 8, blush * 0.75f);
  }
  switch (extra_) {
    case EXTRA_TEARS:
      for (int i = 0; i < 4; i++) {
        const float p = fmodf(time_ * 0.75f + i * 0.5f + (i > 1 ? 0.27f : 0), 1);
        const float x = i > 1 ? VIEW_W - 26 : 26, y = 74 + p * p * 46;
        const float r = 4.5f * smooth(p * 5);
        capsule(x, y - r * 1.3f, x, y, r * 0.45f, fade);
        capsule(x, y, x, y + 0.5f, r, fade);
      }
      break;
    case EXTRA_SLEEP:
      for (int i = 0; i < 3; i++) {
        const float p = fmodf(time_ * 0.33f + i / 3.0f, 1), k = 2.5f + p * 5;
        const float x = 104 + p * 34 + sinf(p * 9) * 3, y = 44 - p * 32;
        const float a = fade * smooth(p * 5) * smooth((1 - p) * 4);
        capsule(x - k, y - k, x + k, y - k, 1.2f, a);
        capsule(x + k, y - k, x - k, y + k, 1.2f, a);
        capsule(x - k, y + k, x + k, y + k, 1.2f, a);
      }
      break;
    case EXTRA_SWEAT: {
      const float p = fmodf(time_ * 0.6f, 1), y = 18 + p * p * 34;
      const float a = fade * smooth((1 - p) * 4), r = 4.5f * smooth(p * 6);
      capsule(147, y - r * 1.5f, 147, y, r * 0.4f, a);
      capsule(147, y, 147, y + 0.5f, r, a);
      break;
    }
    case EXTRA_ALERT: {
      const float pop = smooth(moodTime_ / 0.18f), x = 147;  // sát hơn sẽ bị góc bo che
      capsule(x, 11, x, 11 + 10 * pop, 2.6f, fade);
      capsule(x, 29, x, 29.3f, 2.6f, fade);
      break;
    }
    case EXTRA_QUESTION: {
      const float x = 20, y = 18 + sinf(time_ * 3) * 1.5f;
      const float pts[][2] = {{-5, -3}, {-3.5f, -7}, {0, -8.5f}, {4, -7}, {5, -3}, {3, 0.5f}, {0, 3}, {0, 6}};
      for (int i = 0; i < 7; i++) capsule(x + pts[i][0], y + pts[i][1], x + pts[i + 1][0], y + pts[i + 1][1], 1.5f, fade);
      capsule(x, y + 11.5f, x, y + 12, 1.9f, fade);
      break;
    }
    default: break;
  }
}

void Face::drawBars() {
  if (musicMix_ < 0.05f) return;
  // Màn bo góc bán kính 8,18 mm, khoảng 33 đơn vị. Thu dải cột vào để cột ngoài cùng không bị góc che.
  constexpr float LEFT = 16, STEP = (VIEW_W - 2 * LEFT) / (BAR_COUNT - 1), HALF = 2.4f;
  const float full = 54 * musicMix_, floor = VIEW_H - 9;
  for (int i = 0; i < BAR_COUNT; i++) {
    const float x = LEFT + i * STEP, top = floor - 3 - bars_[i] * full;
    // Chuyển màu từ xanh lá sang tím theo tần số
    const float t = i / (BAR_COUNT - 1.0f);
    const float r = mix(BASE[0], 190, t), g = mix(BASE[1], 90, t), b = mix(BASE[2], 255, t);
    paint(x - 4, top - 1, x + 4, floor + 1, r, g, b,
          [=](float px, float py) { return cover(boxDistance(px - x, py - (top + floor) * 0.5f, HALF, (floor - top) * 0.5f, HALF)); });
    if (peaks_[i] > bars_[i] + 0.04f) {
      const float y = floor - 5 - peaks_[i] * full;
      paint(x - 4, y - 2, x + 4, y + 2, 255, 255, 255,
            [=](float px, float py) { return 0.8f * cover(boxDistance(px - x, py - y, HALF, 1, 1)); });
    }
  }
}

void Face::renderBand(uint16_t* band, int top, int rows) {
  band_ = band;
  bandTop_ = top;
  bandRows_ = rows;
  memset(band, 0, SCREEN_W * rows * sizeof(uint16_t));
  drawBars();
  drawEye(0);
  drawEye(1);
  drawMouth();
  drawExtras();
}

}  // namespace teemo
