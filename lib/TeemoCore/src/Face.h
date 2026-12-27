#pragma once
#include <stdint.h>

// Khuôn mặt tham số: mỗi nét mặt là một bộ số, chuyển qua lại bằng lò xo nên luôn mềm.
// Không phụ thuộc Arduino. Kết quả là khung hình RGB565 296x240 đã khử răng cưa.
namespace teemo {

// Điểm ảnh thật của màn 2.01 inch đặt ngang
constexpr int SCREEN_W = 296;
constexpr int SCREEN_H = 240;
// Mọi toạ độ của khuôn mặt tính trên khung 160x128, lúc vẽ mới phóng lên màn thật
constexpr float VIEW_W = 160;
constexpr float VIEW_H = 128;
constexpr float SCALE = SCREEN_W / VIEW_W;
constexpr int BAR_COUNT = 20;

enum Mood : uint8_t {
  // 9 nét mặt của bản cũ, giữ nguyên thứ tự
  MOOD_NORMAL, MOOD_HAPPY, MOOD_ANGRY, MOOD_LAUGH, MOOD_BLANK,
  MOOD_SURPRISED, MOOD_SUSPICIOUS, MOOD_DEAD, MOOD_YESNO,
  // Nét mặt mới
  MOOD_JOY, MOOD_SMUG, MOOD_WINK, MOOD_CURIOUS, MOOD_FOCUSED, MOOD_BORED,
  MOOD_SLEEPY, MOOD_ASLEEP, MOOD_SAD, MOOD_CRY, MOOD_SCARED, MOOD_SHY,
  MOOD_LOVE, MOOD_STAR, MOOD_DIZZY, MOOD_FURIOUS,
  MOOD_COUNT
};

enum EyeShape : uint8_t { EYE_BOX, EYE_ARC, EYE_HEART, EYE_CROSS, EYE_SQUEEZE, EYE_RING, EYE_STAR, EYE_SPIRAL };
enum Extra : uint8_t { EXTRA_NONE, EXTRA_TEARS, EXTRA_SLEEP, EXTRA_SWEAT, EXTRA_ALERT, EXTRA_QUESTION };

struct EyePose {
  float x, y, w, h;
  float r;        // bo góc
  float lidIn;    // mí trên phía sống mũi, 0 mở hẳn tới 1 khép hẳn
  float lidOut;   // mí trên phía ngoài
  float cheek;    // má đẩy mí dưới lên, 0 tới 1
  float curve;    // độ cong của mắt dạng nét, dương = cong lên
};

struct FacePose {
  EyePose eye[2];  // 0 = bên trái màn hình
  float mouthY, mouthW, mouthCurve, mouthOpen, mouthThick;
  float roll;      // nghiêng cả mặt, radian
  float blush;     // 0 tới 1
  float red, green, blue;
};

class Face {
 public:
  Face();
  void setMood(uint8_t mood);
  uint8_t mood() const { return mood_; }
  // Hướng nhìn thêm vào liếc mắt tự nhiên, -1 tới 1 theo chiều màn hình
  void lookAt(float x, float y) { lookX_ = x; lookY_ = y; }
  // Chế độ nhạc: mắt thu nhỏ lên trên, cột phổ ở dưới. bars dài BAR_COUNT, giá trị 0 tới 1
  void setMusic(bool on) { music_ = on; }
  void setBars(const float* bars);
  void blink() { if (blinkTime_ < 0) blinkTime_ = 0; }
  void update(float dt);
  // Vẽ cả màn. ESP32 không đủ RAM liền mạch cho cỡ này nên robot vẽ từng dải bằng renderBand.
  void render(uint16_t* frame) { renderBand(frame, 0, SCREEN_H); }
  // Vẽ các dòng từ top, band chứa rows * SCREEN_W điểm ảnh
  void renderBand(uint16_t* band, int top, int rows);

  static const char* moodName(uint8_t mood);

 private:
  float random(float lo, float hi);
  void applyMood(uint8_t mood);
  void drawEye(int side);
  void drawMouth();
  void drawExtras();
  void drawBars();
  void capsule(float x0, float y0, float x1, float y1, float r, float alpha);
  void disc(float x, float y, float rx, float ry, float alpha);
  template <typename Coverage>
  void paint(float x0, float y0, float x1, float y1, float red, float green, float blue, Coverage coverage);

  FacePose now_, speed_, target_;
  uint8_t shape_[2], nextShape_[2];
  uint8_t extra_ = EXTRA_NONE;
  uint8_t mood_ = MOOD_NORMAL, shown_ = MOOD_NORMAL;
  float time_ = 0, moodTime_ = 0;
  float open_ = 0;        // độ mở mắt chung, dùng cho chớp mắt
  float blinkTime_ = 0;   // âm = không chớp
  float nextBlink_ = 2;
  bool blinks_ = true;
  float gazeX_ = 0, gazeY_ = 0, gazeToX_ = 0, gazeToY_ = 0, nextGaze_ = 1;
  float lookX_ = 0, lookY_ = 0;
  float offsetX_ = 0, offsetY_ = 0, pulse_ = 1;
  bool music_ = false;
  float musicMix_ = 0;
  float bars_[BAR_COUNT] = {}, peaks_[BAR_COUNT] = {};
  uint32_t seed_ = 2463534242u;
  uint16_t* band_ = nullptr;
  int bandTop_ = 0, bandRows_ = 0;
};

}  // namespace teemo
