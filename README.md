# TEEMO

Firmware ESP32 cho robot để bàn hai chân, lấy cảm hứng từ EMO: 35 động tác, 25 nét mặt và chế độ nhạc.

## Điều khiển

| Chạm | Chế độ nhảy | Chế độ nét mặt | Chế độ nhạc |
|---|---|---|---|
| Một bên phải / trái | Động tác kế / trước, ngắt êm động tác đang chạy | Nét mặt kế / trước | |
| Nhanh cả hai bên | Vuốt ve, rồi trở lại tự diễn | Vuốt ve | |
| Giữ cả hai 3 giây | Sang nét mặt | Sang nhạc | Về nhảy |

Có thể thử qua Serial 115200: `d 12` chạy động tác 12, `d -1` cho robot tự diễn, `f 5` hiện nét mặt 5, `m 2` sang chế độ 2, `s 0` nhích servo ở kênh 0, `b 0 -3` thử độ bù cho kênh 0, `v 5` đặt âm lượng (0 đến 10), `k 0` xem khoảng cách và độ nghiêng (-1 là chưa học được tư thế đứng).

Cảm biến khoảng cách nằm dưới cằm và nhìn chếch xuống mặt bàn, bình thường đo được khoảng 60 mm. Số đo ngắn hẳn đi là có vật chắn, dài hẳn ra là mép bàn; robot giật mình và lùi lại. Mỗi nét mặt có tiếng kêu riêng.

Cảm biến chuyển động LSM6DSL nhận biết bốn việc. Trong chế độ nhạc robot không đổi nét mặt hay kêu, nhưng vẫn thả lỏng servo khi ngã.

| Robot bị | Phản ứng |
|---|---|
| Nhấc lên | Ngạc nhiên rồi tò mò, ngừng đạp chân cho tới khi được đặt xuống |
| Lắc | Chóng mặt và kêu, ngừng đạp chân |
| Ngã (nghiêng quá 50 độ) | Ngắt xung cả bốn servo, chờ được dựng dậy |
| Gõ nhẹ | Giật mình, hoặc tỉnh lại nếu đang buồn ngủ. Chỉ nhận khi chân đứng yên và không chạm hai cảm biến trên đầu |

Khi bật, để robot đứng yên trên bàn khoảng 2 giây để nó nhớ tư thế thẳng đứng. Ngưỡng nằm ở đầu `Balance.cpp`, riêng độ nhạy cú gõ là `TAP_THRESHOLD` trong `MotionSensor.h`.

## Phần cứng

Firmware này dành cho mạch V2.1 (ESP32-WROOM-32D).

| Bộ phận | Nối vào ESP32 |
|---|---|
| 4 servo, qua PCA9685 | I2C 0x43, SDA 21, SCL 22, kênh 0 đến 3 |
| Màn hình HZ020QPBS01, TFT 2.01 inch 240x296, ST7789P3 | SCK 14, MOSI 13, CS 15, DC 12, RST 27, đèn nền 4 |
| Cảm ứng TOUCH1, TOUCH0 | 36, 39 |
| Micro MAX9812 | 32 |
| Loa MAX98357 | DIN 16, BCLK 25, LRC 26 |
| Cảm biến khoảng cách VL53L1X | I2C 0x29, ngắt 17 |
| Cảm biến chuyển động LSM6DSL | I2C 0x6A, ngắt 33 |
| Thẻ nhớ (chưa dùng) | CS 5, SCK 18, MISO 19, MOSI 23 |
| Đo pin, phát hiện sạc (chưa dùng) | 34, 35 |

### Đèn nền màn hình

Trên mạch V2.1, IO4 nối tới đèn nền qua R43 (240 Ω), không có transistor. Đèn nền của màn này là 4 LED, 80 mA ở khoảng 3 V, nên nối thẳng thì chỉ được cỡ 1 mA, gần như tối đen. Cần thêm một MOSFET kênh N như AO3400: G nối chân BL trên mạch, S nối GND, D nối LEDK. LEDA nối 5 V qua 47 Ω (khoảng 43 mA).

Cáp của màn có 15 chân bước 0,3 mm: 1 LEDK, 2 GND, 3 TE (để trống), 4 SDA, 5 D/C, 6 CLK, 7 CS, 8 RST, 9 đến 11 nối 3,3 V, 12 và 13 GND, 14 và 15 LEDA.

### Lần nạp đầu tiên

Cho tới khi bạn đổi `SERVOS_CHECKED`, robot giữ cả bốn servo ở 90 độ và không nhảy, để tránh kẹt servo khi số kênh sai.

1. **Trước khi lắp trục vào chân:** nạp firmware, cắm 4 servo, cấp điện và đợi servo đứng yên. Lắp trục ở nấc cho chân gần thẳng nhất.
2. **Dò từng kênh:** nhấc robot khỏi bàn, mở Serial 115200, gõ `s 0`. Một khớp nhích 15 độ rồi về, lặp 3 lần. Ghi lại khớp nào và nhích về phía nào, rồi làm tiếp `s 1`, `s 2`, `s 3`. Trái phải là của chính robot.
3. **Sửa bảng `SERVOS`** trong `include/Config.h`: ghi số kênh vào đúng dòng của khớp, rồi ghi chiều theo bảng này (chân trái và chân phải như nhau). Nếu điều bạn thấy giống dòng chữ in ra thì kênh đó đã đúng.

   | Bạn thấy | `reversed` |
   |---|---|
   | Hông: mũi chân xoay sang trái robot | `false` |
   | Hông: mũi chân xoay sang phải robot | `true` |
   | Cổ chân: mép ngoài bàn chân chúc xuống | `false` |
   | Cổ chân: mép ngoài bàn chân hếch lên | `true` |

4. **Chỉnh đứng thẳng:** gõ `b 0 3` hoặc `b 0 -3` để bù thử 3 độ cho kênh 0, tương tự với kênh khác. Vừa ý thì ghi các số đó vào cột `trim`. Lệch quá 9 độ thì nên lắp lại trục sang nấc khác.
5. Đổi `SERVOS_CHECKED` thành `true`, nạp lại, đặt robot lên bàn rồi gõ `d 0`. Robot phải đi tới.
6. Nếu hình bị ngược, soi gương hay sai màu, gõ `p` kèm một số từ 0 đến 31 (ý nghĩa ghi ở `PANEL_TWEAK`) cho tới khi đúng, rồi ghi số đó vào `include/Config.h`.
7. Nếu chạm trái phải bị ngược, đổi `PIN_TOUCH_L` và `PIN_TOUCH_R`.

## Cấu trúc

- `include/Config.h`: chân cắm, kênh, độ bù và chiều quay từng servo, thứ tự màu màn hình. Chỉnh robot ở đây.
- `lib/TeemoCore`: phần không phụ thuộc phần cứng.
  - `Moves.cpp`: bảng mốc của các động tác. Thêm động tác là thêm một bảng và một dòng trong `MOVES`.
  - `Motion.cpp`: nội suy mượt giữa các mốc, về thẳng êm khi bị ngắt.
  - `Face.cpp`: các nét mặt, chớp mắt, liếc mắt và vẽ khử răng cưa.
  - `Brain.cpp`: xử lý chạm, vật chắn, mép bàn, chế độ và chọn động tác ngẫu nhiên.
  - `Balance.cpp`: nhận ra bị ngã, bị lắc, bị nhấc từ gia tốc và con quay.
  - `Spectrum.cpp`: phân tích âm thanh.
  - `Voice.cpp`: tiếng kêu của từng nét mặt.
- `src/Display.cpp`: nhận ra chip màn hình (ST7789 hoặc JD9853) và đẩy hình bằng DMA.
- `src/ServoDriver.h`: phát xung servo qua PCA9685.
- `src/MotionSensor.h`: đọc LSM6DSL.
- `src/main.cpp`: nối TeemoCore với servo, màn hình, cảm biến và micro.

## Build và kiểm tra

```
pio run -e TEEMO -t upload
pio test -e native
```

`pio test` chạy trên máy tính, không cần robot nhưng cần trình biên dịch C++ (gcc hoặc clang).
