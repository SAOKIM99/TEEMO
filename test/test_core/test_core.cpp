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

// Thân robot giả: nghiêng quanh trục z hoặc x của chip, chip gắn dựng đứng với trọng lực dọc theo -y
struct Body {
  float roll = 0, pitch = 0;  // độ
  float push[3] = {};         // g, ngoài trọng lực
  float turn[3] = {};         // độ/giây, ngoài phần do nghiêng
  void step(Brain& b, float newRoll, float newPitch, bool tapped = false) {
    MotionSample s;
    const float r = newRoll / 57.29578f, p = newPitch / 57.29578f;
    const float up[3] = {-sinf(r) * cosf(p), -cosf(r) * cosf(p), -sinf(p)};
    const float noise = 0.01f * (rand() / (float)RAND_MAX - 0.5f);
    for (int i = 0; i < 3; i++) {
      s.accel[i] = up[i] + push[i] + noise;
      s.gyro[i] = turn[i] + 1.5f;  // con quay lệch sẵn
    }
    // Chỉ dùng một góc mỗi lần nên tốc độ xoay nằm đúng trên một trục
    s.gyro[2] += (newRoll - roll) / DT;
    s.gyro[0] -= (newPitch - pitch) / DT;
    roll = newRoll;
    pitch = newPitch;
    b.feel(s, tapped);
    b.update(DT, false, false);
  }
  void stay(Brain& b, float seconds) {
    for (float t = 0; t < seconds; t += DT) step(b, roll, pitch);
  }
};

static void settleOnTable(Brain& b, Body& body, uint8_t mode) {
  b.begin(5);
  b.setMode(mode);
  b.see(60);
  body.stay(b, 3);
  TEST_ASSERT_FLOAT_WITHIN(1, 0, b.tilt());
  TEST_ASSERT_FALSE(b.limp());
  b.takeSound();
  body.stay(b, 1.5f);
}

static void test_fall() {
  for (int axis = 0; axis < 2; axis++)
    for (int side = -1; side <= 1; side += 2) {
      Brain b;
      Body body;
      settleOnTable(b, body, MODE_FACE);
      b.setMode(MODE_DANCE);
      b.choose(0);
      body.stay(b, 0.5f);
      // Đổ xuống trong 0,4 giây: servo phải được thả trước khi chạm bàn
      for (float a = 0; a < 80; a += 2) body.step(b, axis ? 0 : side * a, axis ? side * a : 0);
      TEST_ASSERT_TRUE(b.limp());
      b.see(Brain::FAR);
      for (int i = 0; i < 1500; i++) {
        body.step(b, body.roll, body.pitch);
        TEST_ASSERT_TRUE(b.limp());
        TEST_ASSERT_EQUAL(-1, b.motion().current());
      }
      TEST_ASSERT_EQUAL(MOOD_DEAD, b.mood());
      while (fabsf(body.roll) + fabsf(body.pitch) > 1) body.step(b, body.roll * 0.97f, body.pitch * 0.97f);
      b.see(60);
      body.stay(b, 2.5f);
      TEST_ASSERT_FALSE(b.limp());
      bool moved = false;
      for (int i = 0; i < 500; i++) {
        body.step(b, 0, 0);
        moved |= b.motion().busy();
      }
      TEST_ASSERT_TRUE(moved);
    }

  // Bật lên khi đang nằm: chưa biết tư thế đứng nhưng vẫn không được đạp chân
  Brain b;
  Body body;
  body.pitch = 88;
  b.begin(5);
  b.see(Brain::FAR);
  body.stay(b, 5);
  TEST_ASSERT_TRUE(b.limp());
  while (body.pitch > 1) body.step(b, 0, body.pitch * 0.97f);
  b.see(60);
  body.stay(b, 2);
  TEST_ASSERT_FALSE(b.limp());
}

static void test_shake() {
  Brain b;
  Body body;
  settleOnTable(b, body, MODE_DANCE);
  b.see(Brain::FAR);
  for (float t = 0; t < 2; t += DT) {
    body.push[0] = 1.2f * sinf(t * 25);
    body.step(b, 0, 0);
  }
  TEST_ASSERT_EQUAL(MOOD_DIZZY, b.mood());
  TEST_ASSERT_EQUAL(MOOD_DIZZY, b.takeSound());
  TEST_ASSERT_FALSE(b.motion().busy());
  body.push[0] = 0;
  b.see(60);
  body.stay(b, 5);
  TEST_ASSERT_NOT_EQUAL(MOOD_DIZZY, b.mood());
}

static void test_lift() {
  // Có và không có cảm biến khoảng cách, lúc đang nghỉ và lúc đang nhảy
  for (int c = 0; c < 4; c++) {
    const bool distance = c & 1, dancing = c & 2;
    Brain b;
    Body body;
    settleOnTable(b, body, MODE_FACE);
    if (!distance) b.see(Brain::NO_SENSOR);
    b.setMode(MODE_DANCE);
    if (dancing) {
      b.choose(0);
      body.stay(b, 0.6f);
      TEST_ASSERT_TRUE(b.motion().busy());
    }
    if (distance) b.see(Brain::FAR);
    bool surprised = false;
    int busy = 0;
    for (float t = 0; t < 12; t += DT) {
      body.step(b, 6 * sinf(t * 3), 0);  // tay cầm không bao giờ yên hẳn
      surprised |= b.mood() == MOOD_SURPRISED;
      TEST_ASSERT_FALSE(retreating(b));
      if (t > 8) busy += b.motion().busy();
    }
    TEST_ASSERT_TRUE(surprised);
    TEST_ASSERT_EQUAL(0, busy);
    if (distance) b.see(60);
    bool moved = false;
    for (float t = 0; t < 6; t += DT) {
      body.step(b, 0, 0);
      moved |= b.motion().busy();
    }
    TEST_ASSERT_TRUE(moved);
  }

  // Mép bàn thật: dừng lại, thân đứng yên, rồi vẫn phải lùi
  Brain b;
  Body body;
  settleOnTable(b, body, MODE_FACE);
  b.setMode(MODE_DANCE);
  b.choose(0);
  body.stay(b, 0.6f);
  b.see(Brain::FAR);
  bool back = false;
  for (float t = 0; t < 2.5f; t += DT) {
    body.step(b, 0, 0);
    back |= retreating(b);
  }
  TEST_ASSERT_TRUE(back);

  // Bị đẩy nhưng vẫn thấy mặt bàn chỗ cũ thì không phải bị nhấc
  Brain d;
  Body pushed;
  settleOnTable(d, pushed, MODE_FACE);
  for (float t = 0; t < 1; t += DT) pushed.step(d, 3 * sinf(t * 6), 0);
  TEST_ASSERT_EQUAL(-1, d.takeSound());
}

static void test_knock() {
  Brain b;
  Body body;
  settleOnTable(b, body, MODE_FACE);
  body.step(b, 0, 0, true);
  body.stay(b, 0.5f);
  TEST_ASSERT_EQUAL(MOOD_SURPRISED, b.takeSound());
  // Loa đang kêu làm rung thân thì không tính
  body.stay(b, 0.5f);
  body.step(b, 0, 0, true);
  body.stay(b, 0.5f);
  TEST_ASSERT_EQUAL(-1, b.takeSound());
  // Đang ngủ thì tỉnh dậy
  b.setFace(MOOD_ASLEEP);
  b.takeSound();
  body.stay(b, 3);
  body.step(b, 0, 0, true);
  body.stay(b, 0.5f);
  TEST_ASSERT_EQUAL(MOOD_HAPPY, b.mood());
  // Chạm vào cảm biến trên đầu cũng gây rung, chỉ được tính là chạm
  body.stay(b, 4);
  b.takeSound();
  body.step(b, 0, 0, true);
  run(b, 0.3f, true, false);
  run(b, 0.5f);
  TEST_ASSERT_NOT_EQUAL(MOOD_SURPRISED, b.mood());
  TEST_ASSERT_NOT_EQUAL(MOOD_HAPPY, b.mood());
}

// Nhảy làm thân nghiêng tới 25 độ và nện xuống bàn: không được tưởng là ngã, lắc hay gõ
static void test_dancing_is_not_a_fall() {
  Brain b;
  Body body;
  settleOnTable(b, body, MODE_DANCE);
  float roll = 0;
  for (int i = 0; i < 60000; i++) {
    const float target = fmaxf(-25, fminf(25, (b.motion().angle(ANKLE_L) - b.motion().angle(ANKLE_R)) / 2));
    roll += (target - roll) * 0.1f;
    const bool busy = b.motion().busy();
    body.push[1] = busy && i % 30 == 0 ? 1.0f : 0;
    body.step(b, roll, 0, body.push[1] > 0);
    TEST_ASSERT_FALSE(b.limp());
    const int sound = b.takeSound(), move = b.motion().current();
    if (sound == MOOD_SURPRISED || sound == MOOD_DIZZY) TEST_ASSERT_TRUE(move >= 0 && MOVES[move].mood == sound);
  }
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
  RUN_TEST(test_fall);
  RUN_TEST(test_shake);
  RUN_TEST(test_lift);
  RUN_TEST(test_knock);
  RUN_TEST(test_dancing_is_not_a_fall);
  return UNITY_END();
}
