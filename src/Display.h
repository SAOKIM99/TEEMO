#pragma once
#include <Arduino.h>
#include <driver/spi_master.h>

// Màn TFT 2.01 inch 240x296 đặt ngang. Module này được bán với cùng tên ST7789 nhưng có cái lại dùng
// chip JD9853, khác cách khởi động, chiều soi gương và thứ tự màu, nên phải hỏi mã chip lúc bật.
//
// Ảnh gửi theo từng dải bằng DMA: trong lúc dải này đang truyền thì CPU vẽ dải kế tiếp.
class Display {
 public:
  static constexpr int WIDTH = 296, HEIGHT = 240, BAND_ROWS = 20;
  // Các bit của tweak, để chỉnh khi hình chưa đúng
  enum : uint8_t { FLIP = 1, MIRROR = 2, SWAP_COLORS = 4, INVERT = 8, CENTERED = 16 };

  struct Pins {
    uint8_t sck, mosi, cs, dc, rst;
  };

  bool begin(const Pins& pins, uint8_t tweak);
  void setTweak(uint8_t tweak);
  // Hai bộ đệm luân phiên, trả về cái đang rảnh. Gọi sau sendBand thì không đụng dải đang truyền.
  uint16_t* band() { return bands_[next_]; }
  void startFrame();
  void sendBand(int rows);  // gửi dải vừa vẽ, điểm ảnh RGB565 thường
  void endFrame();

 private:
  uint32_t readId();
  void command(uint8_t code, const uint8_t* data = nullptr, size_t size = 0);
  void write(const uint8_t* data, size_t size);
  void wait();

  Pins pins_ = {};
  bool jd9853_ = false;
  int startX_ = 0;
  spi_device_handle_t spi_ = nullptr;
  spi_transaction_t pending_ = {};
  bool sending_ = false;
  uint16_t* bands_[2] = {};
  int next_ = 0;
};
