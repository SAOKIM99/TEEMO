#pragma once
#include <stddef.h>
#include <stdint.h>

// Bộ điều khiển chuyển động, không phụ thuộc Arduino nên chạy được cả trên máy tính.
//
// Mọi góc là độ lệch so với tư thế đứng thẳng (servo logic 90):
//   hông:     âm = bàn chân xoay theo chiều kim đồng hồ khi nhìn từ trên xuống
//   cổ chân:  dương = mép ngoài bàn chân chúc xuống
namespace teemo {

enum Joint : uint8_t { HIP_L, ANKLE_L, HIP_R, ANKLE_R, JOINT_COUNT };

// Giới hạn chung cho mọi động tác. Hông trái chỉ tới được +20 vì servo của nó
// lắp lệch 10 độ và bị chặn ở 120, nên cả hai hông dùng chung ±20 cho cân.
constexpr float HIP_LIMIT = 20;
constexpr float ANKLE_MIN = -80;
constexpr float ANKLE_MAX = 50;

struct Key {
  uint16_t ms;                // thời gian đi từ mốc trước tới mốc này
  int8_t angle[JOINT_COUNT];  // hông trái, cổ chân trái, hông phải, cổ chân phải
};

struct Move {
  const char* name;
  const Key* intro;
  uint8_t introCount;
  const Key* loop;
  uint8_t loopCount;
  uint8_t mood;     // Mood đi kèm khi robot tự diễn
  uint8_t reps;     // số lần lặp mặc định
  int8_t look;      // hướng liếc mắt: -1 trái robot, 1 phải robot
  bool mirror;      // đổi trái phải
};

extern const Move MOVES[];
extern const uint8_t MOVE_COUNT;

class Motion {
 public:
  // Bắt đầu động tác. Nếu đang dở động tác khác, robot về thẳng thật êm rồi mới vào.
  void play(uint8_t move, uint8_t reps, float rate = 1);
  // Bỏ động tác hiện tại và về tư thế đứng thẳng, không giật.
  void stop();
  void update(float dt);

  float angle(uint8_t joint) const { return pos_[joint]; }
  bool busy() const { return phase_ != REST; }
  int current() const { return phase_ == PLAYING ? move_ : -1; }

 private:
  enum Phase : uint8_t { REST, SETTLING, PLAYING };
  void begin();
  void settle();
  int keyCount() const;
  void key(int index, float out[JOINT_COUNT], float& ms) const;
  void loadSegment();

  float pos_[JOINT_COUNT] = {};
  float vel_[JOINT_COUNT] = {};
  // Đoạn nội suy hiện tại
  float p0_[JOINT_COUNT] = {}, p1_[JOINT_COUNT] = {};
  float m0_[JOINT_COUNT] = {}, m1_[JOINT_COUNT] = {};
  float segment_ = 0, time_ = 0;
  // Về thẳng
  float from_[JOINT_COUNT] = {}, fromVel_[JOINT_COUNT] = {};
  float settleTime_ = 0;

  Phase phase_ = REST;
  uint8_t move_ = 0, reps_ = 1;
  float rate_ = 1;
  int index_ = 0;
  bool queued_ = false;
};

}  // namespace teemo
