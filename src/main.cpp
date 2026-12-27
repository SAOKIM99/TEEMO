#include <Arduino.h>
#include <ESP_I2S.h>
#include <VL53L1X.h>

#include <atomic>

#include "Brain.h"
#include "Config.h"
#include "Display.h"
#include "MotionSensor.h"
#include "ServoDriver.h"
#include "Spectrum.h"
#include "Voice.h"

using namespace teemo;

// Các việc chạy độc lập, việc này không bao giờ phải chờ việc kia:
//   control  100 lần/giây, lõi 1: đọc chạm, quyết định, điều khiển servo
//   display  tối đa 33 lần/giây, lõi 0: vẽ khuôn mặt theo từng dải và đẩy ra màn hình
//   listen   lõi 1, ưu tiên thấp nhất: thu micro, chỉ làm việc trong chế độ nhạc
//   sense    lõi 0: đọc chuyển động gần 100 lần/giây, khoảng cách xuống mặt bàn 20 lần/giây
//   speak    lõi 0: tạo tiếng kêu và đưa ra loa

static Brain brain;

// Control ghi, display và listen chỉ đọc
static std::atomic<uint8_t> sharedMode{MODE_DANCE};
static std::atomic<uint8_t> sharedMood{MOOD_SLEEPY};
static std::atomic<float> sharedLook{0};

static std::atomic<int> sharedDistance{Brain::NO_SENSOR};  // mm, sense ghi
static std::atomic<int> sharedSound{-1};     // nét mặt cần kêu, speak lấy ra
static std::atomic<int> sharedVolume{VOLUME};
static std::atomic<int> sharedTweak{PANEL_TWEAK};
static std::atomic<int> sharedFrameMs{0};

static std::atomic<bool> sharedTap{false};      // chân ngắt của LSM6DSL báo có cú gõ
static std::atomic<bool> sharedFeeling{false};  // sharedMotion còn mới
static MotionSample sharedMotion;
static portMUX_TYPE motionLock = portMUX_INITIALIZER_UNLOCKED;

static float sharedBars[BAR_COUNT];
static portMUX_TYPE barsLock = portMUX_INITIALIZER_UNLOCKED;

static ServoDriver servoDriver;

static const char* const JOINT_NAMES[JOINT_COUNT] = {"hông trái", "cổ chân trái", "hông phải", "cổ chân phải"};

// Bản sao của SERVOS để chỉnh thử độ bù bằng lệnh "b"
static ServoConfig servos[JOINT_COUNT] = {SERVOS[0], SERVOS[1], SERVOS[2], SERVOS[3]};

// Dò kênh: tăng góc một servo thêm 15 độ, giữ một lúc rồi về chỗ cũ, lặp 3 lần. Các khớp khác đứng yên.
// Chỉ đi về một phía để nhìn ra cả khớp lẫn chiều quay.
constexpr float PROBE_CYCLE = 2, PROBE_RAMP = 0.3f, PROBE_ANGLE = 15;
constexpr int PROBE_REPEATS = 3;
static int probeJoint = -1;
static float probeTime = 0;

static float probeOffset() {
  const float t = fmodf(probeTime, PROBE_CYCLE), half = PROBE_CYCLE / 2;
  return PROBE_ANGLE * constrain(fminf(t, half + PROBE_RAMP - t) / PROBE_RAMP, 0.0f, 1.0f);
}

static int jointOf(int channel) {
  for (int j = 0; j < JOINT_COUNT; j++)
    if (servos[j].channel == channel) return j;
  Serial.println("Số kênh phải từ 0 đến 3");
  return -1;
}

static void probeChannel(int channel) {
  const int j = jointOf(channel);
  if (j < 0) return;
  probeJoint = j;
  probeTime = 0;
  const bool hip = j == HIP_L || j == HIP_R, reversed = servos[j].reversed;
  Serial.printf("Kênh %d. Nếu Config.h đúng thì bạn thấy: %s, %s, rồi về chỗ cũ\n", channel, JOINT_NAMES[j],
                hip ? (reversed ? "mũi chân xoay sang phải robot" : "mũi chân xoay sang trái robot")
                    : (reversed ? "mép ngoài bàn chân hếch lên" : "mép ngoài bàn chân chúc xuống"));
}

static void setTrim(int channel, float trim) {
  const int j = jointOf(channel);
  if (j < 0) return;
  servos[j].trim = constrain(trim, -20.0f, 20.0f);
  Serial.printf("Kênh %d (%s): độ bù %.1f, tắt nguồn là mất, nhớ ghi vào Config.h\n", channel, JOINT_NAMES[j], servos[j].trim);
}

static bool startServos() { return servoDriver.begin(Wire, SERVO_DRIVER_ADDRESS, SERVO_DRIVER_CLOCK); }

static void writeServos() {
  // Chưa dò xong thì luôn giữ góc đứng, kể cả khi mạch đang nằm trên bàn, để còn lắp trục servo
  const bool limp = SERVOS_CHECKED && brain.limp() && probeJoint < 0;
  float pulses[ServoDriver::CHANNELS] = {};
  for (int j = 0; j < JOINT_COUNT; j++) {
    const ServoConfig& s = servos[j];
    // Chặn theo góc của khớp chứ không theo góc servo, nên đổi độ bù hay chiều quay vẫn an toàn
    const bool hip = j == HIP_L || j == HIP_R;
    const float joint = SERVOS_CHECKED ? constrain(brain.motion().angle(j), hip ? -HIP_LIMIT : ANKLE_MIN, hip ? HIP_LIMIT : ANKLE_MAX) : 0;
    float angle = 90 + (s.reversed ? -joint : joint) + s.trim;
    if (j == probeJoint) angle += probeOffset();
    angle = constrain(angle, 0.0f, 180.0f);
    pulses[s.channel] = PULSE_MIN + (PULSE_MAX - PULSE_MIN) * angle / 180;
  }

  // Mất liên lạc thì thử khởi động lại chip mỗi giây, mặt và cảm ứng vẫn chạy
  static bool online = true;
  static uint32_t retryAt = 0;
  if (!online && (int32_t)(millis() - retryAt) < 0) return;
  const bool ok = (online || startServos()) && (limp ? servoDriver.release() : servoDriver.setPulses(pulses));
  if (ok != online) Serial.println(ok ? "PCA9685 đã trả lời lại" : "PCA9685 không trả lời, kiểm tra I2C 0x43");
  online = ok;
  if (!ok) retryAt = millis() + 1000;
}

// Lệnh qua Serial để thử nhanh: "d 12" động tác 12, "d -1" ngẫu nhiên, "f 5" nét mặt 5, "m 2" chế độ 2,
// "s 0" nhích servo ở kênh 0 để biết nó là khớp nào và quay chiều nào, "b 0 -3" thử độ bù -3 độ cho kênh 0, "v 5" âm lượng 0 tới 10, "k 0" xem cảm biến,
// "p 1" chỉnh hình như PANEL_TWEAK trong Config.h
static void readCommands() {
  static char line[16];
  static uint8_t length = 0;
  while (Serial.available()) {
    const char c = Serial.read();
    if (c != '\n' && c != '\r') {
      if (length < sizeof(line) - 1) line[length++] = c;
      continue;
    }
    line[length] = 0;
    if (length > 1) {
      const int value = atoi(line + 1);
      if (line[0] == 'd') {
        if (brain.mode() != MODE_DANCE) brain.setMode(MODE_DANCE);
        brain.choose(value);
      } else if (line[0] == 'f' && value >= 0 && value < MOOD_COUNT) {
        if (brain.mode() != MODE_FACE) brain.setMode(MODE_FACE);
        brain.setFace(value);
      } else if (line[0] == 'm' && value >= 0 && value < MODE_COUNT) {
        brain.setMode(value);
      } else if (line[0] == 's') {
        probeChannel(value);
      } else if (line[0] == 'b') {
        char* rest;
        const int channel = strtol(line + 1, &rest, 10);
        setTrim(channel, strtof(rest, nullptr));
      } else if (line[0] == 'v') {
        sharedVolume = constrain(value, 0, 10);
        sharedSound = MOOD_HAPPY;
      } else if (line[0] == 'k') {
        Serial.printf("Khoảng cách: %d mm, nghiêng: %.0f độ, vẽ một khung mất %d ms\n", sharedDistance.load(),
                      brain.tilt(), sharedFrameMs.load());
      } else if (line[0] == 'p') {
        sharedTweak = value & 31;
      }
    }
    length = 0;
  }
}

static void logChanges() {
  static int move = -1, mode = -1, mood = -1;
  if (brain.mode() != mode) Serial.printf("Chế độ %d\n", mode = brain.mode());
  if (brain.mood() != mood) {
    mood = brain.mood();
    Serial.printf("Nét mặt %d: %s\n", mood, Face::moodName(mood));
  }
  static bool limp = false;
  if (brain.limp() != limp) Serial.println((limp = brain.limp()) ? "Bị ngã, đã thả lỏng servo" : "Đã đứng thẳng lại");
  if (brain.motion().current() != move) {
    move = brain.motion().current();
    if (move >= 0) Serial.printf("Động tác %d: %s\n", move, MOVES[move].name);
  }
}

static void feelMotion() {
  if (!sharedFeeling) {
    brain.feelNothing();
    return;
  }
  portENTER_CRITICAL(&motionLock);
  const MotionSample sample = sharedMotion;
  portEXIT_CRITICAL(&motionLock);
  brain.feel(sample, sharedTap.exchange(false));
}

static void controlTask(void*) {
  constexpr uint32_t PERIOD_MS = 10;
  TickType_t wake = xTaskGetTickCount();
  while (true) {
    readCommands();
    if (probeJoint < 0) {
      brain.see(sharedDistance);
      feelMotion();
      brain.update(PERIOD_MS / 1000.0f, digitalRead(PIN_TOUCH_L), digitalRead(PIN_TOUCH_R));
    } else if ((probeTime += PERIOD_MS / 1000.0f) >= PROBE_CYCLE * PROBE_REPEATS) {
      probeJoint = -1;
    }
    writeServos();
    const int sound = brain.takeSound();
    if (sound >= 0) sharedSound = sound;
    sharedMode = brain.mode();
    sharedMood = brain.mood();
    // Bên trái của robot là bên phải màn hình khi nhìn từ phía trước
    sharedLook = -brain.lookX();
    logChanges();
    vTaskDelayUntil(&wake, pdMS_TO_TICKS(PERIOD_MS));
  }
}

static void displayTask(void*) {
  static Display display;
  static Face face;
  static_assert(Display::WIDTH == SCREEN_W && Display::HEIGHT == SCREEN_H, "khuôn mặt phải vẽ đúng cỡ màn");
  int tweak = sharedTweak;
  if (!display.begin({PIN_TFT_SCK, PIN_TFT_MOSI, PIN_TFT_CS, PIN_TFT_DC, PIN_TFT_RST}, tweak)) {
    Serial.println("Không bật được màn hình");
    vTaskDelete(nullptr);
  }
  digitalWrite(PIN_TFT_LED, HIGH);

  constexpr uint32_t PERIOD_MS = 30;
  uint32_t last = millis();
  while (true) {
    const uint32_t now = millis();
    face.setMood(sharedMood);
    face.lookAt(sharedLook, 0);
    face.setMusic(sharedMode == MODE_MUSIC);
    float bars[BAR_COUNT];
    portENTER_CRITICAL(&barsLock);
    memcpy(bars, sharedBars, sizeof(bars));
    portEXIT_CRITICAL(&barsLock);
    face.setBars(bars);
    face.update((now - last) / 1000.0f);
    last = now;
    if (tweak != sharedTweak) display.setTweak(tweak = sharedTweak);
    display.startFrame();
    for (int y = 0; y < SCREEN_H; y += Display::BAND_ROWS) {
      face.renderBand(display.band(), y, Display::BAND_ROWS);
      display.sendBand(Display::BAND_ROWS);
    }
    display.endFrame();
    const uint32_t spent = millis() - now;
    sharedFrameMs = spent;
    vTaskDelay(pdMS_TO_TICKS(spent < PERIOD_MS ? PERIOD_MS - spent : 1));
  }
}

static void listenTask(void*) {
  static Spectrum spectrum;
  constexpr uint32_t STEP_US = 1000000 / Spectrum::RATE;
  // Micro nối qua tụ C12 mà mạch không có điện trở phân áp, nên tín hiệu sẽ trôi về 0 V và mất nửa sóng.
  // Bật cả hai điện trở kéo trong ESP32 để giữ mức giữa. Phải làm sau lần đọc đầu vì nó tắt chúng đi.
  analogRead(PIN_MIC);
  gpio_set_pull_mode(static_cast<gpio_num_t>(PIN_MIC), GPIO_PULLUP_PULLDOWN);

  uint32_t last = millis();
  while (true) {
    if (sharedMode != MODE_MUSIC) {
      vTaskDelay(pdMS_TO_TICKS(100));
      last = millis();
      continue;
    }
    float* samples = spectrum.samples();
    uint32_t due = micros();
    for (int i = 0; i < Spectrum::SAMPLES; i++) {
      while ((int32_t)(micros() - due) < 0) {
      }
      samples[i] = analogRead(PIN_MIC);
      due += STEP_US;
    }
    const uint32_t now = millis();
    spectrum.process((now - last) / 1000.0f);
    last = now;
    portENTER_CRITICAL(&barsLock);
    memcpy(sharedBars, spectrum.bars(), sizeof(sharedBars));
    portEXIT_CRITICAL(&barsLock);
    vTaskDelay(1);
  }
}

static void IRAM_ATTR onTap() { sharedTap = true; }

// Trả về false khi cảm biến chưa chạy.
static bool pollMotion() {
  static MotionSensor sensor;
  static bool online = false, reported = false;
  static uint32_t retryAt = 0;
  if (!online) {
    if ((int32_t)(millis() - retryAt) < 0) return false;
    online = sensor.begin(Wire, MOTION_ADDRESS);
    if (!online) {
      if (!reported) Serial.println("LSM6DSL không trả lời, kiểm tra I2C 0x6A");
      reported = true;
      retryAt = millis() + 5000;
      return false;
    }
    reported = false;
    vTaskDelay(pdMS_TO_TICKS(100));  // chờ con quay ổn định
    sharedTap = false;
  }
  MotionSample sample;
  online = sensor.read(sample);
  if (!online) return false;
  portENTER_CRITICAL(&motionLock);
  sharedMotion = sample;
  portEXIT_CRITICAL(&motionLock);
  return true;
}

static void pollDistance() {
  static VL53L1X sensor;
  static bool online = false, reported = false;
  static uint32_t retryAt = 0, seen = 0;
  constexpr uint32_t STALE_MS = 500;
  if (!online) {
    if ((int32_t)(millis() - retryAt) < 0) return;
    sensor.setBus(&Wire);
    sensor.setTimeout(100);
    online = sensor.init();
    if (!online) {
      if (!reported) Serial.println("VL53L1X không trả lời, kiểm tra I2C 0x29");
      reported = true;
      retryAt = millis() + 5000;
      return;
    }
    reported = false;
    // Chế độ gần: tới khoảng 1,3 m, ít bị ánh sáng trong phòng làm nhiễu
    sensor.setDistanceMode(VL53L1X::Short);
    sensor.setMeasurementTimingBudget(33000);
    sensor.startContinuous(50);
    seen = millis();
  }
  if (sensor.dataReady()) {
    const int mm = sensor.read(false);
    switch (sensor.ranging_data.range_status) {
      case VL53L1X::RangeValid:
      case VL53L1X::RangeValidMinRangeClipped:
      case VL53L1X::RangeValidNoWrapCheckFail: sharedDistance = mm; break;
      case VL53L1X::MinRangeFail: sharedDistance = 0; break;
      case VL53L1X::SignalFail:
      case VL53L1X::OutOfBoundsFail: sharedDistance = Brain::FAR; break;
      default: break;  // nhiễu nhất thời, giữ số đo trước
    }
    seen = millis();
  } else if (millis() - seen >= STALE_MS) {
    sharedDistance = Brain::NO_SENSOR;  // ngừng gửi số đo thì khởi động lại cảm biến
    online = false;
  }
}

// Chung bus I2C với servo. Wire tự khoá từng lần truyền, và control chỉ ghi nên không đọc nhầm dữ liệu.
// Vì vậy mọi cảm biến I2C phải đọc trong cùng việc này.
static void senseTask(void*) {
  pinMode(PIN_MOTION_INT, INPUT_PULLDOWN);
  attachInterrupt(PIN_MOTION_INT, onTap, RISING);
  while (true) {
    sharedFeeling = pollMotion();
    pollDistance();
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}

static void speakTask(void*) {
  static I2SClass speaker;
  static Voice voice;
  speaker.setPins(PIN_SPEAKER_BCLK, PIN_SPEAKER_LRC, PIN_SPEAKER_DIN);
  if (!speaker.begin(I2S_MODE_STD, Voice::RATE, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO)) {
    Serial.println("Không bật được loa");
    vTaskDelete(nullptr);
  }
  constexpr int CHUNK = 160;
  int16_t mono[CHUNK], stereo[CHUNK * 2];
  while (true) {
    const int sound = sharedSound.exchange(-1);
    if (sound >= 0) voice.say(sound);
    const float level = sharedVolume / 10.0f;
    voice.render(mono, CHUNK, level * level);  // tai nghe theo tỉ lệ log, bình phương cho đều nấc
    for (int i = 0; i < CHUNK; i++) stereo[2 * i] = stereo[2 * i + 1] = mono[i];
    // write chờ tới khi bộ đệm có chỗ. Vẫn gửi khi im lặng để chip loa không mất xung nhịp và kêu lụp bụp.
    if (speaker.write(reinterpret_cast<uint8_t*>(stereo), sizeof(stereo)) == 0) vTaskDelay(1);
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_TOUCH_L, INPUT);
  pinMode(PIN_TOUCH_R, INPUT);

  // Giữ đèn nền tắt cho tới khi màn hình được xoá, để không thấy nhiễu lúc bật
  pinMode(PIN_TFT_LED, OUTPUT);
  digitalWrite(PIN_TFT_LED, LOW);

  brain.begin(esp_random());
  Wire.begin(PIN_SDA, PIN_SCL, I2C_HZ);
  startServos();
  writeServos();
  if (!SERVOS_CHECKED) Serial.println("Chưa dò kênh servo nên robot chỉ đứng thẳng. Gõ s 0 đến s 3, xem README.");

  xTaskCreatePinnedToCore(controlTask, "control", 4096, nullptr, 3, nullptr, 1);
  xTaskCreatePinnedToCore(displayTask, "display", 6144, nullptr, 2, nullptr, 0);
  xTaskCreatePinnedToCore(listenTask, "listen", 4096, nullptr, 1, nullptr, 1);
  xTaskCreatePinnedToCore(senseTask, "sense", 4096, nullptr, 1, nullptr, 0);
  xTaskCreatePinnedToCore(speakTask, "speak", 4096, nullptr, 3, nullptr, 0);
}

void loop() { vTaskDelete(nullptr); }
