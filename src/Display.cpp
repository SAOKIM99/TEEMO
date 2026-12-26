#include "Display.h"

#include <esp_heap_caps.h>

namespace {

constexpr int SPI_HZ = 40000000;
constexpr uint8_t INVOFF = 0x20, INVON = 0x21, SLPOUT = 0x11, DISPON = 0x29, CASET = 0x2A, RASET = 0x2B, RAMWR = 0x2C,
                  MADCTL = 0x36, COLMOD = 0x3A, RDDID = 0x04;
constexpr uint8_t MAD_MY = 0x80, MAD_MX = 0x40, MAD_MV = 0x20, MAD_BGR = 0x08;

// Bộ nhớ chip có 320 dòng, tấm nền chỉ hiện 296. Tấm ST7789P3 dùng phần giữa (theo code mẫu của OSPTEK cho tấm
// cùng cỡ), tấm JD9853 dùng phần đầu. SHIFT đổi sang kiểu kia.
constexpr int HIDDEN_LINES = 320 - Display::WIDTH;

// Mỗi dòng: lệnh, số byte, dữ liệu. Lấy từ Panel_JD9853 của LovyanGFX (giấy phép FreeBSD),
// cũng là bộ ESPHome dùng cho module có in chữ "TFT 2.01 SPI".
const uint8_t JD9853_SETUP[] = {
    0xDF, 2, 0x98, 0x53,
    0xDE, 1, 0x00,
    0xB2, 1, 0x38,
    0xB7, 4, 0x00, 0x29, 0x00, 0x51,
    0xBB, 6, 0x28, 0x2F, 0x55, 0x73, 0x63, 0xF0,
    0xC0, 2, 0x22, 0xA2,
    0xC1, 1, 0x12,
    0xC3, 8, 0x7D, 0x08, 0x08, 0x0C, 0xC2, 0x72, 0x22, 0x88,
    0xC4, 12, 0x00, 0x00, 0xA0, 0x79, 0x0A, 0x0B, 0x16, 0x79, 0x0A, 0x0B, 0x16, 0x82,
    0xC8, 32, 0x3F, 0x29, 0x23, 0x20, 0x27, 0x2D, 0x2A, 0x2B, 0x2A, 0x28, 0x25, 0x17, 0x12, 0x0D, 0x07, 0x02,
              0x3F, 0x29, 0x23, 0x20, 0x27, 0x2D, 0x2A, 0x2B, 0x2A, 0x28, 0x25, 0x17, 0x12, 0x0D, 0x07, 0x02,
    0xD0, 5, 0x04, 0x04, 0x6A, 0x1C, 0x03,
    0xD7, 2, 0x00, 0x20,
    0xE6, 1, 0x10,
    0xDE, 1, 0x01,
    0xBB, 1, 0x04,
    0xD7, 1, 0x12,
    0xB7, 5, 0x03, 0x13, 0xE5, 0x38, 0x38,
    0xC1, 3, 0x14, 0x15, 0xC0,
    0xC2, 2, 0x06, 0x3A,
    0xC4, 2, 0x72, 0x12,
    0xBE, 1, 0x00,
    0xDE, 1, 0x00,
};

}  // namespace

// Màn không có chân gửi dữ liệu về, nhưng chip trả lời ngay trên chân SDA. Đọc chậm bằng tay trước khi bật SPI.
uint32_t Display::readId() {
  auto clock = [this] {
    delayMicroseconds(1);
    digitalWrite(pins_.sck, HIGH);
    delayMicroseconds(1);
  };
  digitalWrite(pins_.cs, LOW);
  digitalWrite(pins_.dc, LOW);
  pinMode(pins_.mosi, OUTPUT);
  for (int bit = 7; bit >= 0; bit--) {
    digitalWrite(pins_.sck, LOW);
    digitalWrite(pins_.mosi, RDDID >> bit & 1);
    clock();
  }
  pinMode(pins_.mosi, INPUT_PULLDOWN);
  digitalWrite(pins_.dc, HIGH);
  uint32_t id = 0;
  // Một nhịp trống rồi tới 24 bit. Số nhịp trống có thể khác nhau giữa các chip nên lấy dư, bên dưới dò theo từng bit.
  for (int i = 0; i < 32; i++) {
    digitalWrite(pins_.sck, LOW);
    clock();
    id = id << 1 | digitalRead(pins_.mosi);
  }
  digitalWrite(pins_.sck, LOW);
  digitalWrite(pins_.cs, HIGH);
  return id;
}

bool Display::begin(const Pins& pins, uint8_t tweak) {
  pins_ = pins;
  for (uint8_t pin : {pins.sck, pins.cs, pins.dc, pins.rst}) pinMode(pin, OUTPUT);
  digitalWrite(pins.sck, LOW);
  digitalWrite(pins.cs, HIGH);
  digitalWrite(pins.rst, HIGH);
  delay(5);
  digitalWrite(pins.rst, LOW);
  delay(10);
  digitalWrite(pins.rst, HIGH);
  delay(120);

  const uint32_t id = readId();
  bool st7789 = false;
  for (int shift = 0; shift <= 16; shift++) {
    jd9853_ |= (id >> shift & 0xFFFF) == 0x9853;
    st7789 |= (id >> shift & 0xFFFF) == 0x8552;
  }
  // Không nhận ra thì coi là ST7789, vì các lệnh khởi động của nó chung cho cả hai chip
  Serial.printf("Màn hình: %s, mã đọc được %08lx\n", jd9853_ ? "JD9853" : st7789 ? "ST7789" : "chưa rõ chip, thử như ST7789",
                (unsigned long)id);

  spi_bus_config_t bus = {};
  bus.mosi_io_num = pins.mosi;
  bus.miso_io_num = bus.quadwp_io_num = bus.quadhd_io_num = -1;
  bus.sclk_io_num = pins.sck;
  bus.max_transfer_sz = WIDTH * BAND_ROWS * 2;
  spi_device_interface_config_t device = {};
  device.clock_speed_hz = SPI_HZ;
  device.spics_io_num = -1;  // giữ CS thấp suốt một khung nên tự điều khiển
  device.queue_size = 1;
  // HSPI: chân 13 và 14 là chân gốc của bộ này, đi thẳng không qua ma trận GPIO
  if (spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO) != ESP_OK) return false;
  if (spi_bus_add_device(SPI2_HOST, &device, &spi_) != ESP_OK) return false;
  for (auto& band : bands_) {
    band = static_cast<uint16_t*>(heap_caps_malloc(WIDTH * BAND_ROWS * 2, MALLOC_CAP_DMA));
    if (!band) return false;
  }

  digitalWrite(pins.cs, LOW);
  if (jd9853_)
    for (size_t i = 0; i < sizeof(JD9853_SETUP); i += 2 + JD9853_SETUP[i + 1])
      command(JD9853_SETUP[i], &JD9853_SETUP[i + 2], JD9853_SETUP[i + 1]);
  const uint8_t rgb565 = 0x55;
  command(COLMOD, &rgb565, 1);
  digitalWrite(pins.cs, HIGH);
  setTweak(tweak);
  digitalWrite(pins.cs, LOW);
  command(SLPOUT);
  delay(120);
  digitalWrite(pins.cs, HIGH);

  startFrame();
  for (int y = 0; y < HEIGHT; y += BAND_ROWS) {
    memset(band(), 0, WIDTH * BAND_ROWS * 2);
    sendBand(BAND_ROWS);
  }
  endFrame();
  digitalWrite(pins.cs, LOW);
  command(DISPON);
  digitalWrite(pins.cs, HIGH);
  return true;
}

void Display::setTweak(uint8_t tweak) {
  // Tấm nền JD9853 nối ngược chiều cột và xếp màu RGB; tấm ST7789 xếp BGR và cần đảo màu
  uint8_t madctl = MAD_MV | (jd9853_ ? 0 : MAD_MX | MAD_BGR);
  if (tweak & FLIP) madctl ^= MAD_MX | MAD_MY;
  if (tweak & MIRROR) madctl ^= MAD_MX;
  if (tweak & SWAP_COLORS) madctl ^= MAD_BGR;
  const bool invert = !jd9853_ != !!(tweak & INVERT);
  // Đặt ngang thì chiều dòng của chip là chiều ngang của ảnh. Đếm ngược từ dòng 319 thì phải bỏ qua phần bị che.
  const bool centered = !jd9853_ != !!(tweak & SHIFT);
  startX_ = centered ? HIDDEN_LINES / 2 : madctl & MAD_MY ? HIDDEN_LINES : 0;
  digitalWrite(pins_.cs, LOW);
  command(MADCTL, &madctl, 1);
  command(invert ? INVON : INVOFF);
  digitalWrite(pins_.cs, HIGH);
}

void Display::write(const uint8_t* data, size_t size) {
  spi_transaction_t t = {};
  t.length = size * 8;
  if (size <= 4) {
    t.flags = SPI_TRANS_USE_TXDATA;
    memcpy(t.tx_data, data, size);
  } else {
    t.tx_buffer = data;
  }
  spi_device_polling_transmit(spi_, &t);
}

void Display::command(uint8_t code, const uint8_t* data, size_t size) {
  digitalWrite(pins_.dc, LOW);
  write(&code, 1);
  digitalWrite(pins_.dc, HIGH);
  if (size) write(data, size);
}

void Display::startFrame() {
  const uint16_t x0 = startX_, x1 = startX_ + WIDTH - 1, y1 = HEIGHT - 1;
  const uint8_t columns[] = {uint8_t(x0 >> 8), uint8_t(x0), uint8_t(x1 >> 8), uint8_t(x1)};
  const uint8_t rows[] = {0, 0, uint8_t(y1 >> 8), uint8_t(y1)};
  digitalWrite(pins_.cs, LOW);
  command(CASET, columns, sizeof(columns));
  command(RASET, rows, sizeof(rows));
  command(RAMWR);
}

void Display::wait() {
  if (!sending_) return;
  spi_transaction_t* done;
  spi_device_get_trans_result(spi_, &done, portMAX_DELAY);
  sending_ = false;
}

void Display::sendBand(int rows) {
  uint16_t* pixels = bands_[next_];
  const int count = WIDTH * rows;
  for (int i = 0; i < count; i++) pixels[i] = __builtin_bswap16(pixels[i]);  // chip nhận byte cao trước
  wait();
  pending_ = {};
  pending_.length = count * 16;
  pending_.tx_buffer = pixels;
  spi_device_queue_trans(spi_, &pending_, portMAX_DELAY);
  sending_ = true;
  next_ ^= 1;
}

void Display::endFrame() {
  wait();
  digitalWrite(pins_.cs, HIGH);
}
