#include "Face.h"
#include "Motion.h"

// Mỗi mốc: {mili giây, {hông trái, cổ chân trái, hông phải, cổ chân phải}}.
// Cổ chân trái dương + cổ chân phải âm = nghiêng sang phải, chân trái được thả tự do.
// Muốn nghiêng hẳn sang một bên, chân đẩy (góc dương) phải đi trước chân trụ,
// giống bản cũ. Xoay hai cổ chân cùng lúc thì thân chỉ lắc chứ không dồn trọng lượng.
// Động tác bên phải dùng lại bảng bên trái với cờ mirror.
// Hai bàn chân chỉ cách nhau 6,8 mm. Hai hông xoay ngược chiều quá 11 độ, hoặc hai mép ngoài cùng
// chúc quá 25 độ, là chạm nhau. Các góc dưới đây chừa chỗ cho mỗi servo lệch 2 độ.
namespace teemo {

namespace {

const Key FORWARD[] = {
    {200, {14, -4, 14, 18}},   {170, {14, -20, 14, 20}}, {300, {-14, -20, -14, 20}},
    {170, {-14, 0, -14, 6}},   {200, {-14, 18, -14, -4}}, {170, {-14, 20, -14, -20}},
    {300, {14, 20, 14, -20}},  {170, {14, 6, 14, 0}},
};
const Key BACKWARD[] = {
    {200, {-14, -4, -14, 18}}, {170, {-14, -20, -14, 20}}, {300, {14, -20, 14, 20}},
    {170, {14, 0, 14, 6}},     {200, {14, 18, 14, -4}},    {170, {14, 20, 14, -20}},
    {300, {-14, 20, -14, -20}}, {170, {-14, 6, -14, 0}},
};
const Key TURN_LEFT[] = {
    {200, {5, -4, -5, 18}},  {170, {5, -20, -5, 20}}, {300, {-5, -20, 5, 20}},
    {170, {-5, 0, 5, 6}},    {200, {-5, 18, 5, -4}},  {170, {-5, 20, 5, -20}},
    {300, {5, 20, -5, -20}}, {170, {5, 6, -5, 0}},
};
const Key SNEAK[] = {
    {350, {14, -4, 14, 26}},   {250, {14, -25, 14, 25}},  {250, {8, -25, 8, 25}},
    {500, {-14, -25, -14, 25}}, {300, {-14, 0, -14, 6}},  {350, {-14, 26, -14, -4}},
    {250, {-14, 25, -14, -25}}, {250, {-8, 25, -8, -25}}, {500, {14, 25, 14, -25}},
    {300, {14, 6, 14, 0}},
};

const Key HIP_SHAKE[] = {
    {330, {16, 0, 6, 0}},  {330, {20, 0, 20, 0}},   {330, {10, 0, 20, 0}},  {330, {-16, 0, -8, 0}}, {330, {-20, 0, -20, 0}},
    {380, {20, 0, 20, 0}}, {380, {-20, 0, -20, 0}}, {380, {20, 0, 20, 0}}, {380, {-20, 0, -20, 0}},
};
const Key PINCH[] = {
    {250, {-7, 0, 0, 0}},  {250, {-7, 0, 7, 0}},  {330, {7, 0, 7, 0}},   {250, {7, 0, -7, 0}},
    {300, {-7, 0, 7, 0}},  {300, {7, 0, -7, 0}},  {300, {-7, 0, 7, 0}},  {300, {7, 0, -7, 0}},
};
const Key HEEL_BOUNCE[] = {
    {260, {0, 30, 0, 0}}, {260, {0, 0, 0, 4}}, {260, {0, 0, 0, 30}}, {260, {0, 4, 0, 0}},
};
// Nhón trên mép ngoài: hai mép ngoài cách nhau xa nên vững. Nhón trên mép trong thì
// điểm tựa chỉ rộng vài mm và robot V2.1 sẽ đổ.
const Key TIPTOE_IN[] = {{600, {0, 11, 0, 11}}, {150, {0, 12, 0, 12}}};
const Key TIPTOE_TWIST[] = {
    {300, {-14, 12, -14, 12}}, {450, {14, 12, 14, 12}}, {300, {0, 12, 0, 12}},
    {260, {0, 5, 0, 5}},     {260, {0, 12, 0, 12}},   {200, {0, 12, 0, 12}},
};
const Key KICK_IN[] = {{300, {0, 27, 0, -4}}, {260, {0, 28, 0, -26}}};
const Key KICK[] = {{700, {0, -48, 0, -26}}, {180, {0, -50, 0, -26}}, {700, {0, 44, 0, -26}}, {180, {0, 45, 0, -26}}};
const Key TAP_IN[] = {{220, {0, 26, 0, -4}}, {200, {0, 25, 0, -25}}};
const Key TAP[] = {{190, {0, 2, 0, -25}}, {80, {0, 0, 0, -25}}, {190, {0, 23, 0, -25}}, {80, {0, 25, 0, -25}}};
const Key LEG_SWING_IN[] = {{220, {0, 26, 0, -4}}, {200, {0, 25, 0, -25}}};
const Key LEG_SWING[] = {
    {150, {0, 10, 0, -20}},  {330, {20, 24, 20, -20}},   {180, {20, 32, 20, -20}}, {220, {16, 10, 16, -20}},
    {380, {-20, 24, -20, -20}}, {180, {-20, 32, -20, -20}}, {220, {-10, 20, -10, -20}},
};

// Hai cổ chân lệch pha nhau một phần tư vòng, thân lết ngang mà không bước
const Key MOONWALK[] = {
    {200, {0, 9, 0, 9}},     {200, {0, 14, 0, -4}},  {200, {0, 9, 0, -17}}, {200, {0, -4, 0, -22}},
    {200, {0, -17, 0, -17}}, {200, {0, -22, 0, -4}}, {200, {0, -17, 0, 9}}, {200, {0, -4, 0, 14}},
};
const Key SWAY[] = {
    {220, {0, 26, 0, -4}}, {200, {0, 25, 0, -25}}, {420, {0, 25, 0, -25}}, {220, {0, 6, 0, 0}},
    {220, {0, -4, 0, 26}}, {200, {0, -25, 0, 25}}, {420, {0, -25, 0, 25}}, {220, {0, 0, 0, 6}},
};
const Key SALSA[] = {
    {190, {-8, 26, -8, -4}}, {170, {-10, 25, -10, -25}}, {220, {12, 25, 12, -25}}, {200, {4, 6, 4, 0}},
    {190, {8, -4, 8, 26}},   {170, {10, -25, 10, 25}},   {220, {-12, -25, -12, 25}}, {200, {-4, 0, -4, 6}},
    // Nửa sau đảo hông để robot lùi về chỗ cũ, không trôi khỏi bàn
    {190, {8, 26, 8, -4}}, {170, {10, 25, 10, -25}}, {220, {-12, 25, -12, -25}}, {200, {-4, 6, -4, 0}},
    {190, {-8, -4, -8, 26}},   {170, {-10, -25, -10, 25}},   {220, {12, -25, 12, 25}}, {200, {4, 0, 4, 6}},
};
const Key SPRING[] = {{230, {0, 14, 0, 14}}, {230, {0, 0, 0, 0}}};
const Key SHIVER[] = {{70, {3, 0, -3, 0}}, {70, {-3, 0, 3, 0}}};
const Key EXCITED[] = {
    {170, {9, 13, 9, 13}}, {170, {-9, 0, -9, 0}}, {170, {9, 13, 9, 13}}, {170, {-9, 0, -9, 0}},
};
const Key TILT[] = {
    {280, {0, 26, 0, -4}}, {260, {0, 25, 0, -25}}, {500, {5, 25, 5, -25}}, {700, {-5, 25, -5, -25}}, {400, {0, 25, 0, -25}},
};
const Key WAVE_IN[] = {{260, {0, 26, 0, -4}}, {240, {0, 25, 0, -25}}, {260, {0, -6, 0, -26}}};
const Key WAVE[] = {{190, {4, 18, 0, -26}}, {190, {-4, -8, 0, -26}}};
const Key STOMP[] = {
    {200, {0, 18, 0, -4}},  {180, {0, 21, 0, -21}}, {180, {6, -4, 0, -21}}, {160, {0, 17, 0, -21}},
    {180, {6, -4, 0, -21}}, {160, {0, 17, 0, -21}}, {220, {0, 4, 0, 0}},
    {200, {0, -4, 0, 18}},  {180, {0, -21, 0, 21}}, {180, {0, -21, -6, -4}}, {160, {0, -21, 0, 17}},
    {180, {0, -21, -6, -4}}, {160, {0, -21, 0, 17}}, {220, {0, 0, 0, 4}},
};
const Key SHY_IN[] = {{420, {-7, 0, 7, 0}}};
const Key SHY[] = {{420, {-8, 7, 5, -7}}, {420, {-5, -7, 8, 7}}};
const Key SHAKE_NO[] = {{190, {13, 0, 13, 0}}, {240, {-13, 0, -13, 0}}};
const Key NOD_YES[] = {{180, {0, 16, 0, 16}}, {180, {0, 0, 0, 0}}, {160, {0, 13, 0, 13}}, {260, {0, 0, 0, 0}}};
const Key CHA_CHA[] = {
    {190, {-8, 26, -8, -4}}, {170, {-10, 25, -10, -25}}, {240, {12, 25, 12, -25}}, {220, {8, 4, 8, 0}},
    {190, {-8, 0, -8, 0}},   {190, {8, 0, 8, 0}},
    {190, {8, -4, 8, 26}},   {170, {10, -25, 10, 25}},   {240, {-12, -25, -12, 25}}, {220, {-8, 0, -8, 4}},
    {190, {8, 0, 8, 0}},     {190, {-8, 0, -8, 0}},
    // Nửa sau đảo hông để robot lùi về chỗ cũ, không trôi khỏi bàn
    {190, {8, 26, 8, -4}}, {170, {10, 25, 10, -25}}, {240, {-12, 25, -12, -25}}, {220, {-8, 4, -8, 0}},
    {190, {8, 0, 8, 0}},   {190, {-8, 0, -8, 0}},
    {190, {-8, -4, -8, 26}},   {170, {-10, -25, -10, 25}},   {240, {12, -25, 12, 25}}, {220, {8, 0, 8, 4}},
    {190, {-8, 0, -8, 0}},     {190, {8, 0, 8, 0}},
};
const Key SWIRL[] = {
    {220, {4, 26, 4, -4}},    {200, {10, 25, 10, -25}},   {260, {16, 25, 16, -25}}, {220, {14, 0, 14, 0}},
    {220, {8, -4, 8, 26}},    {200, {-4, -25, -4, 25}},   {260, {-16, -25, -16, 25}}, {220, {-14, 0, -14, 0}},
    // Nửa sau đảo hông để robot lùi về chỗ cũ, không trôi khỏi bàn
    {220, {-4, 26, -4, -4}},    {200, {-10, 25, -10, -25}},   {260, {-16, 25, -16, -25}}, {220, {-14, 0, -14, 0}},
    {220, {-8, -4, -8, 26}},    {200, {4, -25, 4, 25}},   {260, {16, -25, 16, 25}}, {220, {14, 0, 14, 0}},
};
const Key STRETCH[] = {
    {800, {0, 14, 0, 14}}, {500, {8, 14, 8, 14}}, {700, {-8, 14, -8, 14}},
    {500, {0, 9, 0, 9}}, {500, {0, 0, 0, 0}},        {280, {0, 26, 0, -4}},
    {260, {0, 25, 0, -25}},  {500, {0, 25, 0, -25}},     {320, {0, 6, 0, 0}},
    {280, {0, -4, 0, 26}},   {260, {0, -25, 0, 25}},     {500, {0, -25, 0, 25}},
};
const Key CELEBRATE[] = {
    {200, {0, 14, 0, 14}}, {200, {0, 0, 0, 0}},     {200, {0, 14, 0, 14}}, {200, {0, 0, 0, 0}},
    {260, {16, 0, 16, 0}},   {300, {-16, 0, -16, 0}}, {300, {16, 0, 16, 0}},   {260, {0, 0, 0, 0}},
    {190, {0, 26, 0, -4}},   {170, {0, 25, 0, -25}},  {220, {0, 25, 0, -25}},  {200, {0, 6, 0, 0}},
    {190, {0, -4, 0, 26}},   {170, {0, -25, 0, 25}},  {220, {0, -25, 0, 25}},  {200, {0, 0, 0, 6}},
};
const Key SAD_IN[] = {{900, {-6, 6, 6, -6}}};
const Key SAD[] = {{1100, {-7, 7, 5, -7}}, {1100, {-4, 5, 7, -5}}};

}  // namespace

#define KEYS(a) a, sizeof(a) / sizeof(a[0])
#define NONE nullptr, 0

const Move MOVES[] = {
    // 14 động tác của bản cũ, giữ nguyên thứ tự
    {"Đi tới", NONE, KEYS(FORWARD), MOOD_NORMAL, 3, 0, false},
    {"Đi lùi", NONE, KEYS(BACKWARD), MOOD_SCARED, 3, 0, false},
    {"Quay phải", NONE, KEYS(TURN_LEFT), MOOD_CURIOUS, 4, 1, true},
    {"Quay trái", NONE, KEYS(TURN_LEFT), MOOD_CURIOUS, 4, -1, false},
    {"Lắc hông", NONE, KEYS(HIP_SHAKE), MOOD_HAPPY, 2, 0, false},
    {"Xoay chụm mở", NONE, KEYS(PINCH), MOOD_SMUG, 2, 0, false},
    {"Nhún hai chân", NONE, KEYS(HEEL_BOUNCE), MOOD_HAPPY, 4, 0, false},
    {"Kiễng xoay", KEYS(TIPTOE_IN), KEYS(TIPTOE_TWIST), MOOD_FOCUSED, 2, 0, false},
    {"Đá chân trái", KEYS(KICK_IN), KEYS(KICK), MOOD_FOCUSED, 3, -1, false},
    {"Đá chân phải", KEYS(KICK_IN), KEYS(KICK), MOOD_FOCUSED, 3, 1, true},
    {"Nhịp chân trái", KEYS(TAP_IN), KEYS(TAP), MOOD_BORED, 4, -1, false},
    {"Nhịp chân phải", KEYS(TAP_IN), KEYS(TAP), MOOD_BORED, 4, 1, true},
    {"Múa chân trái", KEYS(LEG_SWING_IN), KEYS(LEG_SWING), MOOD_JOY, 3, -1, false},
    {"Múa chân phải", KEYS(LEG_SWING_IN), KEYS(LEG_SWING), MOOD_JOY, 3, 1, true},
    // Động tác mới
    {"Trượt sang trái", NONE, KEYS(MOONWALK), MOOD_SMUG, 4, -1, false},
    {"Trượt sang phải", NONE, KEYS(MOONWALK), MOOD_SMUG, 4, 1, true},
    {"Đung đưa", NONE, KEYS(SWAY), MOOD_NORMAL, 3, 0, false},
    {"Salsa", NONE, KEYS(SALSA), MOOD_WINK, 2, 0, false},
    {"Cha cha", NONE, KEYS(CHA_CHA), MOOD_JOY, 1, 0, false},
    {"Lắc vòng", NONE, KEYS(SWIRL), MOOD_DIZZY, 1, 0, false},
    {"Nhún lò xo", NONE, KEYS(SPRING), MOOD_JOY, 5, 0, false},
    {"Phấn khích", NONE, KEYS(EXCITED), MOOD_STAR, 4, 0, false},
    {"Ăn mừng", NONE, KEYS(CELEBRATE), MOOD_LAUGH, 1, 0, false},
    {"Đi rón rén", NONE, KEYS(SNEAK), MOOD_SUSPICIOUS, 2, 0, false},
    {"Nghiêng trái", NONE, KEYS(TILT), MOOD_CURIOUS, 1, -1, true},
    {"Nghiêng phải", NONE, KEYS(TILT), MOOD_CURIOUS, 1, 1, false},
    {"Vẫy chân trái", KEYS(WAVE_IN), KEYS(WAVE), MOOD_HAPPY, 5, -1, false},
    {"Vẫy chân phải", KEYS(WAVE_IN), KEYS(WAVE), MOOD_HAPPY, 5, 1, true},
    {"Giậm chân", NONE, KEYS(STOMP), MOOD_ANGRY, 2, 0, false},
    {"Run rẩy", NONE, KEYS(SHIVER), MOOD_SCARED, 9, 0, false},
    {"Lắc đầu", NONE, KEYS(SHAKE_NO), MOOD_DEAD, 3, 0, false},
    {"Gật đầu", NONE, KEYS(NOD_YES), MOOD_HAPPY, 2, 0, false},
    {"E thẹn", KEYS(SHY_IN), KEYS(SHY), MOOD_SHY, 3, 0, false},
    {"Vươn vai", NONE, KEYS(STRETCH), MOOD_SLEEPY, 1, 0, false},
    {"Buồn thiu", KEYS(SAD_IN), KEYS(SAD), MOOD_SAD, 1, 0, false},
};
const uint8_t MOVE_COUNT = sizeof(MOVES) / sizeof(MOVES[0]);

}  // namespace teemo
