#include "Voice.h"

#include <math.h>

namespace teemo {

namespace {
constexpr float TAU = 6.2831853f;
constexpr float RAMP = 1.0f / (0.006f * Voice::RATE);  // lên xuống trong 6 ms để không nghe tiếng "bụp"
constexpr int MAX_NOTES = 6;

struct Sound {
  Voice::Note notes[MAX_NOTES];  // kết thúc ở nốt dài 0 ms
};

// Cùng thứ tự với enum Mood. Loa 20 mm gần như câm dưới 400 Hz nên mọi nốt đều cao hơn mức đó.
const Sound SOUNDS[] = {
    {{{900, 1000, 70}}},                                                          // NORMAL
    {{{900, 1300, 90}, {1300, 1700, 110}}},                                       // HAPPY
    {{{700, 520, 140}, {0, 0, 40}, {640, 460, 180}}},                             // ANGRY
    {{{1300, 1500, 60}, {0, 0, 30}, {1300, 1500, 60}, {0, 0, 30}, {1400, 1700, 90}}},  // LAUGH
    {{}},                                                                         // BLANK
    {{{900, 2200, 130}, {2200, 2000, 90}}},                                       // SURPRISED
    {{{800, 700, 160}, {700, 900, 140}}},                                         // SUSPICIOUS
    {{{1000, 450, 500}}},                                                         // DEAD
    {{{1000, 1000, 70}, {0, 0, 40}, {1300, 1300, 70}}},                           // YESNO
    {{{1000, 1000, 70}, {1260, 1260, 70}, {1500, 1500, 70}, {2000, 2100, 140}}},  // JOY
    {{{1100, 900, 90}, {900, 1200, 130}}},                                        // SMUG
    {{{1200, 1800, 70}}},                                                         // WINK
    {{{900, 1000, 90}, {1000, 1600, 150}}},                                       // CURIOUS
    {{{1100, 1100, 50}}},                                                         // FOCUSED
    {{{900, 600, 320}}},                                                          // BORED
    {{{700, 850, 250}, {850, 520, 350}}},                                         // SLEEPY
    {{}},                                                                         // ASLEEP
    {{{900, 700, 220}, {0, 0, 50}, {750, 520, 320}}},                             // SAD
    {{{1100, 800, 180}, {1000, 700, 180}, {900, 550, 300}}},                      // CRY
    {{{1700, 1900, 60}, {1600, 1800, 60}, {1700, 1900, 60}, {1500, 1300, 120}}},  // SCARED
    {{{1300, 1450, 80}, {0, 0, 50}, {1450, 1250, 110}}},                          // SHY
    {{{1000, 1300, 130}, {1300, 1200, 90}, {1200, 1800, 200}}},                   // LOVE
    {{{1200, 1200, 50}, {1500, 1500, 50}, {1800, 1800, 50}, {2400, 2400, 120}}},  // STAR
    {{{900, 1400, 130}, {1400, 800, 130}, {800, 1300, 130}, {1300, 600, 200}}},   // DIZZY
    {{{800, 500, 110}, {800, 500, 110}, {700, 420, 220}}},                        // FURIOUS
};
static_assert(sizeof(SOUNDS) / sizeof(SOUNDS[0]) == MOOD_COUNT, "mỗi nét mặt cần một tiếng kêu");
}  // namespace

void Voice::say(uint8_t mood) {
  if (mood >= MOOD_COUNT) return;
  next_ = SOUNDS[mood].notes;
  nextCount_ = 0;
  while (nextCount_ < MAX_NOTES && next_[nextCount_].ms) nextCount_++;
}

void Voice::render(int16_t* out, int count, float volume) {
  for (int i = 0; i < count; i++) {
    // Có tiếng mới thì hạ tiếng cũ về 0 rồi mới chuyển
    if (next_ && gain_ <= 0) {
      notes_ = next_;
      count_ = nextCount_;
      next_ = nullptr;
      note_ = sample_ = 0;
      phase_ = 0;
    }
    const bool playing = !next_ && note_ < count_;
    const bool sounding = playing && notes_[note_].from;
    gain_ = sounding ? fminf(1, gain_ + RAMP) : fmaxf(0, gain_ - RAMP);
    if (playing) {
      const Note& n = notes_[note_];
      const int length = n.ms * RATE / 1000;
      if (n.from) phase_ += (n.from + (n.to - n.from) * (float)sample_ / length) / RATE;
      if (++sample_ >= length) {
        sample_ = 0;
        note_++;
      }
    } else if (gain_ > 0) {
      phase_ += 700.0f / RATE;
    }
    phase_ -= floorf(phase_);
    // Thêm chút hoạ âm bậc hai cho đỡ giống còi điện tử
    const float wave = 0.8f * sinf(TAU * phase_) + 0.2f * sinf(2 * TAU * phase_);
    out[i] = lroundf(wave * gain_ * volume * 32000);
  }
}

}  // namespace teemo
