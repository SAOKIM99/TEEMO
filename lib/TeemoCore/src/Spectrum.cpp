#include "Spectrum.h"

#include <math.h>

namespace teemo {

namespace {
constexpr float TAU = 6.2831853f;
constexpr float LOW_HZ = 80, HIGH_HZ = 3600;
// Biên độ nhỏ nhất (đơn vị ADC) được coi là đầy cột, để phòng yên tĩnh không nhảy loạn
constexpr float QUIET = 60;

void fft(float* re, float* im, int n) {
  for (int i = 1, j = 0; i < n; i++) {
    int bit = n >> 1;
    for (; j & bit; bit >>= 1) j ^= bit;
    j ^= bit;
    if (i < j) {
      float t = re[i]; re[i] = re[j]; re[j] = t;
      t = im[i]; im[i] = im[j]; im[j] = t;
    }
  }
  for (int len = 2; len <= n; len <<= 1) {
    const float stepR = cosf(TAU / len), stepI = -sinf(TAU / len);
    for (int i = 0; i < n; i += len) {
      float wr = 1, wi = 0;
      for (int k = 0; k < len / 2; k++) {
        const int a = i + k, b = a + len / 2;
        const float xr = re[b] * wr - im[b] * wi, xi = re[b] * wi + im[b] * wr;
        re[b] = re[a] - xr; im[b] = im[a] - xi;
        re[a] += xr; im[a] += xi;
        const float next = wr * stepR - wi * stepI;
        wi = wr * stepI + wi * stepR;
        wr = next;
      }
    }
  }
}
}  // namespace

void Spectrum::process(float dt) {
  // Bỏ mức một chiều của micro, nếu không cột đầu tiên luôn kịch trần
  float mean = 0;
  for (float v : re_) mean += v;
  mean /= SAMPLES;
  for (int i = 0; i < SAMPLES; i++) {
    re_[i] = (re_[i] - mean) * (0.5f - 0.5f * cosf(TAU * i / (SAMPLES - 1)));
    im_[i] = 0;
  }
  fft(re_, im_, SAMPLES);

  float raw[BAR_COUNT], loudest = 0;
  const float binHz = (float)RATE / SAMPLES;
  float edge = LOW_HZ;
  const float ratio = powf(HIGH_HZ / LOW_HZ, 1.0f / BAR_COUNT);
  int from = (int)(LOW_HZ / binHz);
  for (int b = 0; b < BAR_COUNT; b++) {
    edge *= ratio;
    int to = (int)(edge / binHz);
    if (to <= from) to = from + 1;
    float peak = 0;
    for (int k = from; k < to && k < SAMPLES / 2; k++) peak = fmaxf(peak, re_[k] * re_[k] + im_[k] * im_[k]);
    from = to;
    raw[b] = sqrtf(peak) * 4 / SAMPLES;  // về đúng biên độ của sóng sin
    loudest = fmaxf(loudest, raw[b]);
  }
  level_ = fmaxf(fmaxf(loudest, QUIET), level_ * expf(-dt / 3));
  const float fall = dt * 2.2f;
  for (int b = 0; b < BAR_COUNT; b++) {
    const float v = sqrtf(raw[b] / level_);  // nén để tiếng nhỏ vẫn thấy
    const float shown = v < 0.18f ? 0 : (v - 0.18f) / 0.82f;
    bars_[b] = fmaxf(shown, bars_[b] - fall);
  }
}

}  // namespace teemo
