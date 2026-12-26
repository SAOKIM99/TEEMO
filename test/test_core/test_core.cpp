#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <unity.h>

#include "Brain.h"
#include "Spectrum.h"
#include "Voice.h"

using namespace teemo;

constexpr float DT = 0.01f;
constexpr float MAX_SPEED = 215;  // độ/giây ở tốc độ gốc, dưới sức của servo SG90

void setUp() {}
void tearDown() {}

static void checkPose(const Motion& m, const char* name) {
  for (int j = 0; j < JOINT_COUNT; j++) {
    const bool hip = j == HIP_L || j == HIP_R;
    const float a = m.angle(j);
    TEST_ASSERT_TRUE_MESSAGE(a >= (hip ? -HIP_LIMIT : ANKLE_MIN) - 0.01f && a <= (hip ? HIP_LIMIT : ANKLE_MAX) + 0.01f, name);
  }
}

static void test_moves_stay_in_limits_and_end_at_rest() {
  for (int i = 0; i < MOVE_COUNT; i++) {
    Motion m;
    m.play(i, 3);
    float last[JOINT_COUNT] = {};
    int ticks = 0;
    while (m.busy()) {
      m.update(DT);
      checkPose(m, MOVES[i].name);
      for (int j = 0; j < JOINT_COUNT; j++) {
        TEST_ASSERT_TRUE_MESSAGE(fabsf(m.angle(j) - last[j]) <= MAX_SPEED * DT, MOVES[i].name);
        last[j] = m.angle(j);
      }
      TEST_ASSERT_TRUE_MESSAGE(++ticks < 6000, MOVES[i].name);
    }
    for (int j = 0; j < JOINT_COUNT; j++) TEST_ASSERT_EQUAL_FLOAT(0, m.angle(j));
  }
}

static void test_interrupt_never_jerks() {
  for (int i = 0; i < MOVE_COUNT; i++)
    for (int cut = 5; cut < 200; cut += 13) {
      Motion m;
      m.play(i, 3);
      float last[JOINT_COUNT] = {}, speed[JOINT_COUNT] = {};
      for (int t = 0; t < cut + 300; t++) {
        if (t == cut) m.play((i + 7) % MOVE_COUNT, 1);
        if (t == cut + 8) m.stop();
        m.update(DT);
        checkPose(m, MOVES[i].name);
        for (int j = 0; j < JOINT_COUNT; j++) {
          const float v = (m.angle(j) - last[j]) / DT;
          // Lúc bị ngắt, vận tốc không được nhảy đột ngột
          if (t >= cut) TEST_ASSERT_TRUE_MESSAGE(fabsf(v - speed[j]) < 75, MOVES[i].name);
          last[j] = m.angle(j);
          speed[j] = v;
        }
      }
      TEST_ASSERT_FALSE(m.busy());
    }
}

static void run(Brain& b, float seconds, bool left = false, bool right = false) {
  for (float t = 0; t < seconds; t += DT) b.update(DT, left, right);
}

static void test_touch() {
  Brain b;
  b.begin(5);
  run(b, 2);
  TEST_ASSERT_TRUE(b.random());
  // Chạm phải giữa lúc đang diễn: phản ứng khi vẫn còn giữ tay
  run(b, 0.15f, false, true);
  TEST_ASSERT_FALSE(b.random());
  TEST_ASSERT_EQUAL(0, b.selected());
  run(b, 0.3f, false, true);
  run(b, 0.1f);
  TEST_ASSERT_EQUAL(0, b.selected());  // giữ lâu vẫn chỉ tính một lần
  run(b, 0.05f, false, true);          // chạm rất nhanh
  run(b, 0.1f);
  TEST_ASSERT_EQUAL(1, b.selected());
  // Vuốt cả hai bên
  run(b, 0.3f, true, true);
  run(b, 0.1f);
  TEST_ASSERT_EQUAL(MOOD_LOVE, b.mood());
  TEST_ASSERT_EQUAL(MODE_DANCE, b.mode());
  run(b, 4);
  TEST_ASSERT_NOT_EQUAL(MOOD_LOVE, b.mood());
}

static void test_mode_hold() {
  Brain b;
  b.begin(5);
  run(b, 0.05f, true, false);  // hai ngón hiếm khi chạm cùng lúc
  run(b, 10, true, true);      // giữ rất lâu cũng chỉ đổi một lần
  TEST_ASSERT_EQUAL(MODE_FACE, b.mode());
  run(b, 0.05f, false, true);
  run(b, 0.2f);
  TEST_ASSERT_EQUAL(MODE_FACE, b.mode());
  TEST_ASSERT_EQUAL(MOOD_NORMAL, b.mood());
  run(b, 0.15f, true, false);
  TEST_ASSERT_EQUAL(MOOD_COUNT - 1, b.mood());
  run(b, 0.2f);
  run(b, 3.2f, true, true);
  TEST_ASSERT_EQUAL(MODE_MUSIC, b.mode());
  run(b, 0.2f);
  run(b, 3.2f, true, true);
  TEST_ASSERT_EQUAL(MODE_DANCE, b.mode());
}

static void test_random_uses_every_move() {
  Brain b;
  b.begin(99);
  bool seen[64] = {};
  for (int i = 0; i < 200000; i++) {
    b.update(DT, false, false);
    checkPose(b.motion(), "ngẫu nhiên");
    if (b.motion().current() >= 0) seen[b.motion().current()] = true;
  }
  for (int i = 0; i < MOVE_COUNT; i++) TEST_ASSERT_TRUE_MESSAGE(seen[i], MOVES[i].name);
}

static void test_faces_render_between_every_mood() {
  Face f;
  // Vùng canh hai đầu bộ đệm để bắt lỗi ghi ra ngoài
  constexpr int GUARD = 512, SIZE = SCREEN_W * SCREEN_H;
  static uint16_t buffer[SIZE + 2 * GUARD];
  for (auto& p : buffer) p = 0xBEEF;
  for (int a = 0; a < MOOD_COUNT; a++)
    for (int b = 0; b < MOOD_COUNT; b++) {
      f.setMood(a);
      for (int i = 0; i < 15; i++) f.update(0.03f);
      f.setMood(b);
      f.lookAt(a % 3 - 1.0f, b % 3 - 1.0f);
      for (int i = 0; i < 8; i++) {
        f.update(0.03f);
        f.render(buffer + GUARD);
      }
      TEST_ASSERT_EQUAL(b, f.mood());
      for (int i = 0; i < 12; i++) f.update(0.03f);
      f.render(buffer + GUARD);
      int lit = 0;
      for (int i = 0; i < SIZE; i++) lit += buffer[GUARD + i] != 0;
      TEST_ASSERT_TRUE_MESSAGE(lit > 80, Face::moodName(b));
    }
  for (int i = 0; i < GUARD; i++) {
    TEST_ASSERT_EQUAL_HEX16(0xBEEF, buffer[i]);
    TEST_ASSERT_EQUAL_HEX16(0xBEEF, buffer[GUARD + SIZE + i]);
  }
}

static int loudestBar(Spectrum& s, float hz, float amplitude) {
  for (int k = 0; k < 40; k++) {
    for (int i = 0; i < Spectrum::SAMPLES; i++)
      s.samples()[i] = 1900 + amplitude * sinf(6.2831853f * hz * i / Spectrum::RATE);
    s.process(0.032f);
  }
  int best = 0;
  for (int i = 0; i < BAR_COUNT; i++)
    if (s.bars()[i] > s.bars()[best]) best = i;
  return best;
}

static void test_spectrum() {
  Spectrum low, mid, high, silent;
  const int a = loudestBar(low, 125, 400), b = loudestBar(mid, 800, 400), c = loudestBar(high, 3000, 400);
  TEST_ASSERT_TRUE(a < b && b < c);
  TEST_ASSERT_TRUE(mid.bars()[b] > 0.9f);
  loudestBar(silent, 800, 1);  // nhiễu cỡ 1 đơn vị ADC
  for (int i = 0; i < BAR_COUNT; i++) TEST_ASSERT_EQUAL_FLOAT(0, silent.bars()[i]);
}

static void look(Brain& b, float seconds, int mm) {
  b.see(mm);
  run(b, seconds);
}

static bool retreating(Brain& b) {
  return b.motion().current() >= 0 && !strcmp(MOVES[b.motion().current()].name, "Đi lùi");
}

static void test_floor_is_not_an_obstacle() {
  Brain b;
  b.begin(5);
  // Mặt bàn cách 60 mm, số đo dao động theo thân robot khi nhảy
  for (int i = 0; i < 60000; i++) {
    b.see(b.motion().busy() ? 50 + i / 7 % 50 : 60);
    b.update(DT, false, false);
    // Vài động tác cũng dùng nét mặt ngạc nhiên, chỉ phản ứng giật mình mới có nó mà không phải của động tác
    const int sound = b.takeSound(), move = b.motion().current();
    if (sound == MOOD_SURPRISED || sound == MOOD_SCARED) TEST_ASSERT_TRUE(move < 0 || MOVES[move].mood == sound);
  }
}

static void test_obstacle() {
  Brain b;
  b.begin(5);
  look(b, 1, 60);
  b.takeSound();
  look(b, 0.05f, 25);  // một số đo lạc không đủ
  look(b, 0.05f, 60);
  TEST_ASSERT_EQUAL(-1, b.takeSound());
  look(b, 0.3f, 25);
  TEST_ASSERT_EQUAL(MOOD_SURPRISED, b.takeSound());
  run(b, 0.6f);
  TEST_ASSERT_TRUE(retreating(b));
  // Vật còn nằm trước mặt thì robot không bao giờ tự đi tới
  for (int i = 0; i < 100000; i++) {
    b.update(DT, false, false);
    TEST_ASSERT_NOT_EQUAL(0, b.motion().current());
  }
  // Tay đang vuốt thì không giật mình
  Brain c;
  c.begin(5);
  look(c, 1, 60);
  c.see(25);
  run(c, 0.3f, true, true);
  TEST_ASSERT_NOT_EQUAL(MOOD_SURPRISED, c.takeSound());
}

static void test_edge() {
  Brain b;
  b.begin(5);
  look(b, 1, 60);
  b.choose(0);  // đi tới
  run(b, 0.5f);
  look(b, 0.3f, Brain::FAR);
  TEST_ASSERT_EQUAL(MOOD_SCARED, b.takeSound());
  run(b, 0.6f);
  TEST_ASSERT_TRUE(retreating(b));
  look(b, 0.5f, 60);
  look(b, 20, 60);
  TEST_ASSERT_TRUE(b.motion().busy() || b.mood() != MOOD_SCARED);

  // Nhấc lên lúc đứng yên: không đạp chân. Quá lâu thì hoạt động lại như không có cảm biến.
  Brain c;
  c.begin(5);
  look(c, 1, 60);
  c.see(Brain::FAR);
  for (float t = 0; t < 7; t += DT) {
    c.update(DT, false, false);
    TEST_ASSERT_FALSE(c.motion().busy());
  }
  bool moved = false;
  for (float t = 0; t < 6; t += DT) {
    c.update(DT, false, false);
    moved |= c.motion().busy();
  }
  TEST_ASSERT_TRUE(moved);

  // Chưa từng thấy mặt bàn thì không coi là mép
  Brain d;
  d.begin(5);
  look(d, 1.5f, Brain::FAR);
  TEST_ASSERT_EQUAL(-1, d.takeSound());
}

static void test_voice() {
  static int16_t out[Voice::RATE * 2];
  constexpr int N = Voice::RATE * 2;
  for (int mood = 0; mood < MOOD_COUNT; mood++) {
    Voice v;
    v.say(mood);
    v.say(mood);
    v.render(out, N, 1);
    TEST_ASSERT_FALSE_MESSAGE(v.busy(), Face::moodName(mood));
    TEST_ASSERT_EQUAL(0, out[N - 1]);
    int peak = 0, step = 0;
    for (int i = 1; i < N; i++) {
      if (abs(out[i]) > peak) peak = abs(out[i]);
      if (abs(out[i] - out[i - 1]) > step) step = abs(out[i] - out[i - 1]);
    }
    if (mood == MOOD_BLANK || mood == MOOD_ASLEEP) TEST_ASSERT_EQUAL(0, peak);
    else TEST_ASSERT_TRUE_MESSAGE(peak > 20000, Face::moodName(mood));
    TEST_ASSERT_TRUE_MESSAGE(step < 36000, Face::moodName(mood));
  }
  // Tiếng mới cắt ngang tiếng cũ không được gây tiếng "bụp"
  Voice v;
  v.say(MOOD_BORED);
  v.render(out, 1000, 1);
  v.say(MOOD_DEAD);
  v.render(out + 1000, 1000, 1);
  // Sóng 1000 Hz của tiếng này tự nó đổi tối đa khoảng 15000 mỗi mẫu
  for (int i = 990; i < 1300; i++) TEST_ASSERT_TRUE(abs(out[i] - out[i - 1]) < 17000);
  Voice mute;
  mute.say(MOOD_HAPPY);
  mute.render(out, N, 0);
  for (int i = 0; i < N; i++) TEST_ASSERT_EQUAL(0, out[i]);
}

static void test_bands_match_full_frame() {
  Face f;
  static uint16_t full[SCREEN_W * SCREEN_H], band[SCREEN_W * 20];
  for (int mood = 0; mood < MOOD_COUNT; mood++) {
    f.setMood(mood);
    for (int i = 0; i < 30; i++) f.update(0.03f);
    f.render(full);
    for (int y = 0; y < SCREEN_H; y += 20) {
      f.renderBand(band, y, 20);
      TEST_ASSERT_EQUAL_MEMORY_MESSAGE(full + y * SCREEN_W, band, sizeof(band), Face::moodName(mood));
    }
  }
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_moves_stay_in_limits_and_end_at_rest);
  RUN_TEST(test_interrupt_never_jerks);
  RUN_TEST(test_touch);
  RUN_TEST(test_mode_hold);
  RUN_TEST(test_random_uses_every_move);
  RUN_TEST(test_faces_render_between_every_mood);
  RUN_TEST(test_bands_match_full_frame);
  RUN_TEST(test_spectrum);
  RUN_TEST(test_floor_is_not_an_obstacle);
  RUN_TEST(test_obstacle);
  RUN_TEST(test_edge);
  RUN_TEST(test_voice);
  return UNITY_END();
}
