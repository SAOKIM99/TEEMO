# TEEMO

Firmware ESP32 cho robot để bàn hai chân, lấy cảm hứng từ EMO: 35 động tác, 25 nét mặt và chế độ nhạc.

## Điều khiển

| Chạm | Chế độ nhảy | Chế độ nét mặt | Chế độ nhạc |
|---|---|---|---|
| Một bên phải / trái | Động tác kế / trước, ngắt êm động tác đang chạy | Nét mặt kế / trước | |
| Nhanh cả hai bên | Vuốt ve, rồi trở lại tự diễn | Vuốt ve | |
| Giữ cả hai 3 giây | Sang nét mặt | Sang nhạc | Về nhảy |

Có thể thử qua Serial 115200: `d 12` chạy động tác 12, `d -1` cho robot tự diễn, `f 5` hiện nét mặt 5, `m 2` sang chế độ 2.

## Cấu trúc

- `include/Config.h`: chân cắm, độ bù và giới hạn từng servo, thứ tự màu màn hình. Chỉnh robot ở đây.
- `lib/TeemoCore`: phần không phụ thuộc phần cứng.
  - `Moves.cpp`: bảng mốc của các động tác. Thêm động tác là thêm một bảng và một dòng trong `MOVES`.
  - `Motion.cpp`: nội suy mượt giữa các mốc, về thẳng êm khi bị ngắt.
  - `Face.cpp`: các nét mặt, chớp mắt, liếc mắt và vẽ khử răng cưa.
  - `Brain.cpp`: xử lý chạm, chế độ và chọn động tác ngẫu nhiên.
  - `Spectrum.cpp`: phân tích âm thanh.
- `src/main.cpp`: nối TeemoCore với servo, màn hình, cảm biến và micro.

## Build và kiểm tra

```
pio run -e TEEMO -t upload
pio test -e native
```

`pio test` chạy trên máy tính, không cần robot nhưng cần trình biên dịch C++ (gcc hoặc clang).
