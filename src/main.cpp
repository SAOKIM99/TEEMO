#include <Arduino.h>
#include <SPI.h>
#include <TFT_ILI9163C.h>

#include <atomic>

#include "Brain.h"
#include "Config.h"
#include "ServoDriver.h"
#include "Spectrum.h"

using namespace teemo;

// Ba việc chạy độc lập, việc này không bao giờ phải chờ việc kia:
//   control  100 lần/giây, lõi 1: đọc chạm, quyết định, điều khiển servo
//   display  ~33 lần/giây, lõi 0: vẽ khuôn mặt vào bộ đệm rồi đẩy ra màn hình
//   listen   lõi 1, ưu tiên thấp nhất: thu micro, chỉ làm việc trong chế độ nhạc

static Brain brain;

// Control ghi, display và listen chỉ đọc
static std::atomic<uint8_t> sharedMode{MODE_DANCE};
static std::atomic<uint8_t> sharedMood{MOOD_SLEEPY};
static std::atomic<float> sharedLook{0};

static float sharedBars[BAR_COUNT];
static portMUX_TYPE barsLock = portMUX_INITIALIZER_UNLOCKED;

static ServoDriver servoDriver;

static const char* const JOINT_NAMES[JOINT_COUNT] = {"hông trái", "cổ chân trái", "hông phải", "cổ chân phải"};

// Dò kênh: lắc một servo ±12 độ quanh chỗ đang đứng trong 3 giây, các khớp khác đứng yên
constexpr float PROBE_SECONDS = 3, PROBE_SWING = 12;
static int probeJoint = -1;
static float probeTime = 0;

static void probeChannel(int channel) {
  for (int j = 0; j < JOINT_COUNT; j++)
    if (SERVOS[j].channel == channel) {
      probeJoint = j;
      probeTime = 0;
      Serial.printf("Đang lắc kênh %d, Config.h đang ghi là %s\n", channel, JOINT_NAMES[j]);
    }
}

static bool startServos() { return servoDriver.begin(Wire, SERVO_DRIVER_ADDRESS, SERVO_DRIVER_CLOCK); }

static void writeServos() {
  float pulses[ServoDriver::CHANNELS] = {};
  for (int j = 0; j < JOINT_COUNT; j++) {
    const ServoConfig& s = SERVOS[j];
    const float logical = 90 + (SERVOS_CHECKED ? brain.motion().angle(j) : 0);
    float angle = (s.reversed ? 180 - logical : logical) + s.trim;
    if (j == probeJoint) angle += PROBE_SWING * sinf(TWO_PI * probeTime);
    angle = constrain(angle, s.min, s.max);
    pulses[s.channel] = PULSE_MIN + (PULSE_MAX - PULSE_MIN) * angle / 180;
  }

  // Mất liên lạc thì thử khởi động lại chip mỗi giây, mặt và cảm ứng vẫn chạy
  static bool online = true;
  static uint32_t retryAt = 0;
  if (!online && (int32_t)(millis() - retryAt) < 0) return;
  const bool ok = (online || startServos()) && servoDriver.setPulses(pulses);
  if (ok != online) Serial.println(ok ? "PCA9685 đã trả lời lại" : "PCA9685 không trả lời, kiểm tra I2C 0x43");
  online = ok;
  if (!ok) retryAt = millis() + 1000;
}

// Lệnh qua Serial để thử nhanh: "d 12" động tác 12, "d -1" ngẫu nhiên, "f 5" nét mặt 5, "m 2" chế độ 2,
// "s 0" lắc servo ở kênh 0 để biết nó là khớp nào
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
  if (brain.motion().current() != move) {
    move = brain.motion().current();
    if (move >= 0) Serial.printf("Động tác %d: %s\n", move, MOVES[move].name);
  }
}

static void controlTask(void*) {
  constexpr uint32_t PERIOD_MS = 10;
  TickType_t wake = xTaskGetTickCount();
  while (true) {
    readCommands();
    if (probeJoint < 0) {
      brain.update(PERIOD_MS / 1000.0f, digitalRead(PIN_TOUCH_L), digitalRead(PIN_TOUCH_R));
    } else if ((probeTime += PERIOD_MS / 1000.0f) >= PROBE_SECONDS) {
      probeJoint = -1;
    }
    writeServos();
    sharedMode = brain.mode();
    sharedMood = brain.mood();
    // Bên trái của robot là bên phải màn hình khi nhìn từ phía trước
    sharedLook = -brain.lookX();
    logChanges();
    vTaskDelayUntil(&wake, pdMS_TO_TICKS(PERIOD_MS));
  }
}

static void pushFrame(TFT_ILI9163C& tft, uint16_t* frame) {
  if (PANEL_BGR)
    for (int i = 0; i < SCREEN_W * SCREEN_H; i++) {
      const uint16_t c = frame[i];
      if (c) frame[i] = c << 11 | (c & 0x07E0) | c >> 11;
    }
  tft.setAddrWindow(0, 0, SCREEN_W - 1, SCREEN_H - 1);
  SPI.beginTransaction(SPISettings(TFT_HZ, MSBFIRST, SPI_MODE0));
  digitalWrite(PIN_TFT_DC, HIGH);
  digitalWrite(PIN_TFT_CS, LOW);
  SPI.writePixels(frame, SCREEN_W * SCREEN_H * sizeof(uint16_t));
  digitalWrite(PIN_TFT_CS, HIGH);
  SPI.endTransaction();
}

static void displayTask(void*) {
  static TFT_ILI9163C tft(PIN_TFT_CS, PIN_TFT_DC, PIN_TFT_RST);
  static Face face;
  uint16_t* frame = static_cast<uint16_t*>(malloc(SCREEN_W * SCREEN_H * sizeof(uint16_t)));
  if (!frame) {
    Serial.println("Không đủ RAM cho màn hình");
    vTaskDelete(nullptr);
  }
  // Gọi trước tft.begin() để thư viện dùng đúng chân; bên trong nó gọi SPI.begin() lần nữa và được bỏ qua
  SPI.begin(PIN_TFT_SCK, -1, PIN_TFT_MOSI, -1);
  tft.begin();
  tft.setRotation(1);
  tft.clearScreen();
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
    face.render(frame);
    pushFrame(tft, frame);
    const uint32_t spent = millis() - now;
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
}

void loop() { vTaskDelete(nullptr); }
