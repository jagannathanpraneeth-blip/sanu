/*
  CAT BUDDY  -  a cat face on a round screen, for an ESP32-C3 / S3 SuperMini or ESP32 DevKit V1
  Adapted from "Bunny Buddy" by Edison Science Corner (ESC Labs),
  https://github.com/EDISON-SCIENCE-CORNER/bunnybuddy  (personal, non-commercial build)

  Hardware: ESP32-S3 SuperMini or ESP32 DevKit V1 + GC9A01 1.28" round TFT (240x240, SPI)
  Library : "GFX Library for Arduino" (Arduino_GFX) by moononournation
  Board   : S3 SuperMini: Tools > Board > esp32 > "ESP32S3 Dev Module", with
              USB CDC On Boot: Enabled, Flash Size: 4MB, Partition Scheme: Huge APP
            DevKit V1:    Tools > Board > esp32 > "DOIT ESP32 DEVKIT V1"
  The pins below switch automatically to match the board you pick.

  WIRING, ESP32-C3 SuperMini (main board; Board: "ESP32C3 Dev Module", USB CDC On Boot: Enabled,
  Partition Scheme: Huge APP)
    Display VCC -> 3V3        Display GND -> GND
    Display SCL -> 4          Display SDA -> 6
    Display CS  -> 7          Display DC  -> 5        Display RES/RST -> 3
    Push button: one leg -> 1, the diagonally opposite leg -> GND
    Battery (via the 5 V boost converter) -> 5V pin, minus -> GND

  WIRING, ESP32-S3 SuperMini (match the labels printed on the board)
    Display VCC -> 3V3        Display GND -> GND
    Display SCL -> 12         Display SDA -> 11
    Display CS  -> 10         Display DC  -> 9        Display RES/RST -> 8
    Push button: one leg -> 4, the diagonally opposite leg -> GND
    Battery (via the 5 V boost converter) -> 5V pin, minus -> GND

  WIRING, ESP32 DevKit V1
    Display VCC -> 3V3        Display GND -> GND
    Display SCL -> D18        Display SDA -> D23      (hardware SPI pins)
    Display CS  -> D5         Display DC  -> D16      Display RES/RST -> D4
    Display BLK -> D17   (only if your display has a BLK pin; then set TFT_BL to 17 below)
    Push button: one leg -> D32, the diagonally opposite leg -> GND (internal pull-up)
    The board's own BOOT button (GPIO0) works as a second button.
    7-pin displays: most have no BLK pin (backlight always on). If yours has BLK but
    no CS instead, set TFT_CS to -1 and TFT_BL to 17.

  MODES  (hold the button ~1 s and release to go to the next mode)
    FACES -> TIMER -> STOPWATCH -> CLOCK -> COLOUR -> FACES ...

  CONTROLS
    FACES : tap = next face          hold 3 s = AUTO mode on/off (green/grey ring)
    TIMER : tap = 1 / 3 / 5 / 10 min, starts by itself 3 s after the last tap
            while running: tap = pause/resume, hold = cancel
            when done: the cat celebrates, tap to go back to the faces
    STOPWATCH : tap = start / stop, hold 3 s while stopped = reset to zero
    CLOCK : tap = switch analog / digital
    COLOUR: tap = next colour theme (pink, white, lilac, mint, peach, sky,
            black+white, white+black) - saved, used everywhere
    Serial Monitor (115200): type a number 0..16 to show that expression.

  WIFI / WEATHER
    With no WiFi saved, the cat opens its own WiFi network "Cat Buddy Setup".
    Join it with a phone: a page opens where you pick your home WiFi, type its
    password and your city. To change it later, hold the button 3 s on the clock
    screen. The OpenWeatherMap key goes in secrets.h (copy secrets_example.h).
    Serial Monitor: type w = forget the saved WiFi, s = open the setup hotspot.
    Everything except the clock and weather works without WiFi.
*/

#include <Arduino_GFX_Library.h>
#include <Preferences.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <time.h>
#include <esp_system.h>
#include <esp_sntp.h>

enum Mode { M_FACES, M_TIMER_SET, M_TIMER_RUN, M_TIMER_DONE, M_STOPWATCH, M_CLOCK, M_COLOUR };
enum Ev   { EV_NONE, EV_SHORT, EV_LONG, EV_VLONG };

// ---------- WiFi / clock / weather settings (secret values live in secrets.h) ----------
#if __has_include("secrets.h")
#include "secrets.h"
#endif
#ifndef SECRET_OWM_KEY
#define SECRET_OWM_KEY  "YOUR_OPENWEATHERMAP_API_KEY"
#define SECRET_OWM_CITY "YOUR_CITY,IN"
#endif
const char *OWM_KEY   = SECRET_OWM_KEY;                    // free key from openweathermap.org
// WiFi name, password and city are typed on the setup page and saved in flash.
char wifiSsid[33] = "", wifiPass[65] = "", wxCity[41] = "";
const char *TZ_INFO   = "IST-5:30";                        // India Standard Time
const bool  CLOCK_24H = false;                             // false = 12-hour clock
const unsigned long WEATHER_EVERY_MS = 10UL * 60 * 1000;   // refresh weather every 10 min
// Battery saver: WiFi switches on only to sync the time and weather, then off again.
// Set to true if the cat is always on USB power and you want weather every 10 minutes.
const bool  WIFI_ALWAYS_ON = false;
const unsigned long WIFI_RESYNC_MS = 3UL * 60 * 60 * 1000; // re-sync every 3 hours
// WiFi transmit power. Full power (19.5 dBm) makes the tiny SuperMini boards hot and,
// with their small antenna, often makes WiFi *less* reliable. 8.5 dBm easily covers a room.
const wifi_power_t WIFI_TX_POWER = WIFI_POWER_8_5dBm;

// ---------- Pins (chosen automatically for the board you compile for) ----------
#if CONFIG_IDF_TARGET_ESP32S3
// ESP32-S3 SuperMini: the whole display sits on one side (3V3, GND, 13..8)
#define TFT_SCK   12     // display SCL  (S3 hardware SPI clock)
#define TFT_MOSI  11     // display SDA  (S3 hardware SPI data)
#define TFT_CS    10     // display CS
#define TFT_DC     9     // display DC
#define TFT_RST    8     // display RES / RST
#define TFT_BL    -1     // display BLK (-1 = no BLK pin; e.g. 13 if you have one)
#define BTN_PIN    0     // on-board BOOT button (active LOW)
#define FACE_BTN   4     // push button to GND (active LOW, internal pull-up)
#elif CONFIG_IDF_TARGET_ESP32C3
// ESP32-C3 SuperMini (avoid 2, 8 and 9: they decide how the chip boots; 8 is the blue LED)
#define TFT_SCK    4     // display SCL
#define TFT_MOSI   6     // display SDA
#define TFT_CS     7     // display CS
#define TFT_DC     5     // display DC
#define TFT_RST    3     // display RES / RST
#define TFT_BL    -1     // display BLK (-1 = no BLK pin; e.g. 10 if you have one)
#define BTN_PIN    9     // on-board BOOT button (active LOW)
#define FACE_BTN   1     // push button to GND (active LOW, internal pull-up)
#else
// ESP32 DevKit V1
#define TFT_SCK   18     // display SCL
#define TFT_MOSI  23     // display SDA
#define TFT_CS     5     // display CS  (-1 if your display has no CS pin)
#define TFT_DC    16     // display DC
#define TFT_RST    4     // display RES / RST
#define TFT_BL    -1     // display BLK (-1 = no BLK pin; e.g. 17 if you have one)
#define BTN_PIN    0     // on-board BOOT button (active LOW)
#define FACE_BTN  32     // push button to GND (active LOW, internal pull-up)
#endif

// ---------- Settings ----------
const unsigned long AUTO_INTERVAL_MS = 20000;  // time per expression in auto mode (20 s: calm)
const unsigned long TIMER_START_DELAY = 3000;  // timer starts this long after the last tap
const uint8_t TIMER_OPTS[] = {1, 3, 5, 10};     // timer choices in minutes
const uint8_t BL_NORMAL = 255, BL_SLEEPY = 70; // backlight dims while sleepy (needs a BLK pin)
const unsigned long FRAME_MS = 33;             // ~30 frames/s: smooth, and saves battery
// Display SPI clock. 40 MHz works with short soldered wires; loose jumper wires
// can garble pixels at that speed, so 20 MHz is the safe default (still ~20 frames/s).
// If you still see noise, try 10000000.
const int32_t SPI_HZ = 20000000;

// ---------- Display (full-frame canvas = flicker-free) ----------
Arduino_DataBus *bus = new Arduino_HWSPI(TFT_DC, TFT_CS, TFT_SCK, TFT_MOSI, GFX_NOT_DEFINED);
Arduino_GFX *panel   = new Arduino_GC9A01(bus, TFT_RST, 0, true);
// The whole face is drawn into a RAM canvas, then sent to the screen in one go.
// A full 240x240 frame needs 115 KB in ONE block; the ESP32's largest free block is
// about that size, so setup() tries the full height first and then slightly shorter
// canvases (the rows skipped are at the very top/bottom, outside the round glass).
int CANVAS_H = 240, CANVAS_Y = 0;
int CY0 = 120;                                   // screen centre in canvas coordinates
Arduino_Canvas *cv = nullptr;

// ---------- Colours ----------
constexpr uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) {
  return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
}
// Colours are set by applyTheme() below (change them in the COLOUR menu).
uint16_t C_FACE     = rgb(242, 150, 190);
uint16_t C_INK      = rgb(30, 25, 35);
uint16_t C_WHITE    = rgb(255, 255, 255);
uint16_t C_NOSE     = rgb(190, 30, 90);
uint16_t C_BLUSH    = rgb(250, 100, 145);
uint16_t C_STRIPE   = 0;                      // tabby forehead stripes (set from the face colour)
uint16_t C_MOUTH    = rgb(120, 25, 45);
uint16_t C_TONGUE   = rgb(255, 185, 205);
uint16_t C_HEART    = rgb(215, 15, 65);
uint16_t C_TEAR     = rgb(90, 180, 255);
uint16_t C_BUBBLE   = rgb(185, 225, 255);
uint16_t C_GOLD     = rgb(255, 180, 0);
uint16_t C_ANGRY    = rgb(255, 70, 70);
uint16_t C_ORANGE   = rgb(255, 130, 20);      // clock second hand
uint16_t C_FISH     = rgb(95, 150, 215);
uint16_t C_FISH_D   = rgb(50, 95, 165);
uint16_t C_GREEN    = rgb(0, 200, 90);
uint16_t C_GREY     = rgb(150, 150, 160);
uint16_t C_CLOUD    = rgb(255, 255, 255);
uint16_t C_TRACK    = 0;

// ---------- Colour themes ----------
const char *THEME_NAMES[] = {"PINK", "WHITE", "LILAC", "MINT", "PEACH", "SKY", "BLACK+WHITE", "WHITE+BLACK"};
const int NUM_THEMES = 8;
int theme = 0;

uint16_t lerp565(uint16_t a, uint16_t b, float k);

void applyTheme(int t) {
  theme = (t % NUM_THEMES + NUM_THEMES) % NUM_THEMES;
  // colourful defaults
  C_INK = rgb(30, 25, 35);     C_WHITE = rgb(255, 255, 255); C_NOSE = rgb(190, 30, 90);
  C_BLUSH = rgb(250, 100, 145); C_MOUTH = rgb(120, 25, 45);
  C_TONGUE = rgb(255, 185, 205); C_HEART = rgb(215, 15, 65); C_TEAR = rgb(90, 180, 255);
  C_BUBBLE = rgb(185, 225, 255); C_GOLD = rgb(255, 180, 0);  C_ANGRY = rgb(255, 70, 70);
  C_ORANGE = rgb(255, 130, 20); C_FISH = rgb(95, 150, 215);  C_FISH_D = rgb(50, 95, 165);
  C_GREEN = rgb(0, 200, 90);   C_GREY = rgb(150, 150, 160);  C_CLOUD = rgb(255, 255, 255);
  switch (theme) {
    case 0: C_FACE = rgb(242, 150, 190); break;                                        // pink
    case 1: C_FACE = rgb(252, 248, 252); C_CLOUD = rgb(190, 195, 210); break;          // white
    case 2: C_FACE = rgb(225, 210, 240); break;                                        // lilac
    case 3: C_FACE = rgb(185, 235, 210); break;                                        // mint
    case 4: C_FACE = rgb(255, 205, 170); break;                                        // peach
    case 5: C_FACE = rgb(180, 215, 250); C_BUBBLE = rgb(235, 245, 255); break;         // sky
    case 6:                                                                            // black + white
      C_FACE = rgb(0, 0, 0);       C_INK = rgb(255, 255, 255);  C_WHITE = rgb(0, 0, 0);
      C_NOSE = C_INK; C_BLUSH = rgb(70, 70, 70); C_MOUTH = C_INK; C_TONGUE = C_FACE;
      C_HEART = C_INK; C_TEAR = C_INK; C_BUBBLE = rgb(120, 120, 120); C_GOLD = C_INK; C_ANGRY = C_INK;
      C_ORANGE = C_INK; C_FISH = rgb(150, 150, 150); C_FISH_D = C_INK; C_GREEN = C_INK;
      C_GREY = rgb(110, 110, 110); C_CLOUD = rgb(170, 170, 170);
      break;
    case 7:                                                                            // white + black
      C_FACE = rgb(255, 255, 255); C_INK = rgb(0, 0, 0);        C_WHITE = rgb(255, 255, 255);
      C_NOSE = C_INK; C_BLUSH = rgb(205, 205, 205); C_MOUTH = C_INK; C_TONGUE = C_FACE;
      C_HEART = C_INK; C_TEAR = C_INK; C_BUBBLE = rgb(170, 170, 170); C_GOLD = C_INK; C_ANGRY = C_INK;
      C_ORANGE = C_INK; C_FISH = rgb(150, 150, 150); C_FISH_D = C_INK; C_GREEN = C_INK;
      C_GREY = rgb(140, 140, 140); C_CLOUD = rgb(150, 150, 150);
      break;
  }
  C_TRACK  = lerp565(C_FACE, C_INK, 0.12f);
  C_STRIPE = lerp565(C_FACE, C_INK, 0.30f);
}

uint16_t lerp565(uint16_t a, uint16_t b, float k) {
  int ar = a >> 11, ag = (a >> 5) & 63, ab = a & 31;
  int br = b >> 11, bg = (b >> 5) & 63, bb = b & 31;
  return ((int)(ar + (br - ar) * k) << 11) | ((int)(ag + (bg - ag) * k) << 5) | (int)(ab + (bb - ab) * k);
}

// ---------- Face coordinate system ----------
float S = 1.0f, CXf = 120, CYf = CY0;   // feature scale + centre (for pop / bounce / shake)
float blinkAmt = 0;                      // 0 open .. 1 closed
float lookX = 0, lookY = 0;              // eye gaze offset
float twitch = 0;                        // nose twitch offset

int X(float d) { return (int)lroundf(CXf + d * S); }
int Y(float d) { return (int)lroundf(CYf + d * S); }
int L(float d) { int v = (int)lroundf(d * S); return v < 1 ? 1 : v; }

// Feature positions
const float EX = 50, EY = -14;     // eyes at (+-EX, EY)
const float NY = 22;               // nose y
const float MY = 34;               // mouth y

// ---------- Drawing helpers ----------
void thick(float x0, float y0, float x1, float y1, float th, uint16_t c = C_INK) {
  float ax = X(x0), ay = Y(y0), bx = X(x1), by = Y(y1);
  float r = th * S / 2; if (r < 1) r = 1;
  float dx = bx - ax, dy = by - ay, len = sqrtf(dx * dx + dy * dy);
  if (len > 0.5f) {
    float nx = -dy / len * r, ny = dx / len * r;
    cv->fillTriangle(ax + nx, ay + ny, ax - nx, ay - ny, bx + nx, by + ny, c);
    cv->fillTriangle(ax - nx, ay - ny, bx - nx, by - ny, bx + nx, by + ny, c);
  }
  cv->fillCircle(ax, ay, r, c);
  cv->fillCircle(bx, by, r, c);
}

// Arc in degrees: 0 = 3 o'clock, clockwise. th >= r gives a filled pie.
void arcR(float dx, float dy, float r, float th, float a0, float a1, uint16_t c = C_INK) {
  if (a1 > 360) { arcR(dx, dy, r, th, a0, 360, c); arcR(dx, dy, r, th, 0, a1 - 360, c); return; }
  int inner = (int)lroundf((r - th) * S); if (inner < 0) inner = 0;
  cv->fillArc(X(dx), Y(dy), L(r), inner, a0, a1, c);
}

void heart(float dx, float dy, float sz, uint16_t c = C_HEART) {
  float r = sz * 0.27f;
  cv->fillCircle(X(dx - r), Y(dy - r * 0.4f), L(r), c);
  cv->fillCircle(X(dx + r), Y(dy - r * 0.4f), L(r), c);
  cv->fillTriangle(X(dx - r * 1.95f), Y(dy - r * 0.1f), X(dx + r * 1.95f), Y(dy - r * 0.1f), X(dx), Y(dy + sz * 0.6f), c);
}

void star(float dx, float dy, float R, float rot, uint16_t c = C_GOLD) {
  float ri = R * 0.45f;
  for (int i = 0; i < 5; i++) {
    float a0 = rot + i * 1.2566f - 1.5708f, a1 = a0 + 0.6283f, a2 = a0 + 1.2566f;
    cv->fillTriangle(X(dx), Y(dy), X(dx + cosf(a0) * R), Y(dy + sinf(a0) * R), X(dx + cosf(a1) * ri), Y(dy + sinf(a1) * ri), c);
    cv->fillTriangle(X(dx), Y(dy), X(dx + cosf(a1) * ri), Y(dy + sinf(a1) * ri), X(dx + cosf(a2) * R), Y(dy + sinf(a2) * R), c);
  }
}

void twinkle(float x, float y, float s, uint16_t c = C_GOLD) {
  if (s < 1) return;
  float w = s * 0.28f;
  cv->fillTriangle(X(x), Y(y - s), X(x + w), Y(y), X(x - w), Y(y), c);
  cv->fillTriangle(X(x), Y(y + s), X(x + w), Y(y), X(x - w), Y(y), c);
  cv->fillTriangle(X(x - s), Y(y), X(x), Y(y - w), X(x), Y(y + w), c);
  cv->fillTriangle(X(x + s), Y(y), X(x), Y(y - w), X(x), Y(y + w), c);
}

void tear(float dx, float dy, float r, uint16_t c = C_TEAR) {
  cv->fillCircle(X(dx), Y(dy), L(r), c);
  cv->fillTriangle(X(dx - r * 0.92f), Y(dy - r * 0.4f), X(dx + r * 0.92f), Y(dy - r * 0.4f), X(dx), Y(dy - r * 2.3f), c);
  cv->fillCircle(X(dx - r * 0.35f), Y(dy - r * 0.1f), L(r * 0.25f), C_WHITE);
}

void spiral(float dx, float dy, float R, float rot) {
  for (float a = 0; a < 12.5f; a += 0.22f) {
    float r = R * a / 12.5f;
    cv->fillCircle(X(dx + cosf(a + rot) * r), Y(dy + sinf(a + rot) * r), L(2.4f), C_INK);
  }
}

void vein(float x, float y, float s) {
  arcR(x - s, y - s, s, s * 0.4f, 0, 90, C_ANGRY);
  arcR(x + s, y - s, s, s * 0.4f, 90, 180, C_ANGRY);
  arcR(x + s, y + s, s, s * 0.4f, 180, 270, C_ANGRY);
  arcR(x - s, y + s, s, s * 0.4f, 270, 360, C_ANGRY);
}

// ----- Cat parts -----
// side = -1 for the left eye, +1 for the right eye (lashes go to the outside)

void lashesOpen(float ex, float ey, float rx, float h, float side) {
  float x = ex + side * rx * 0.72f, y = ey - h * 0.68f;
  thick(x, y, x + side * 10, y - 7, 3);
  thick(x + side * 4, y + 6, x + side * 13, y + 2, 3);
}

// Big glossy eye with lashes; blinks automatically
void bigEye(float dx, float dy, float side, float rx = 20, float ry = 23, bool lashes = true) {
  float h = ry * (1.0f - blinkAmt);
  if (h < 5) {                                     // mid-blink: show closed lash eye
    arcR(dx, dy - 10, 18, 5, 20, 160);
    return;
  }
  float ex = dx + lookX, ey = dy + lookY;
  cv->fillEllipse(X(ex), Y(ey), L(rx), L(h), C_INK);
  if (h > ry * 0.5f) {
    cv->fillCircle(X(ex + rx * 0.3f), Y(ey - h * 0.35f), L(rx * 0.38f), C_WHITE);
    cv->fillCircle(X(ex - rx * 0.4f), Y(ey + h * 0.42f), L(rx * 0.17f), C_WHITE);
  }
  if (lashes) lashesOpen(ex, ey, rx, h, side);
}

// Happy closed eye  ∩  with lashes at the outer end
void happyEye(float dx, float dy, float side) {
  arcR(dx, dy + 8, 18, 5, 200, 340);
  float px = dx + side * 16.9f, py = dy + 8 - 6.2f;
  thick(px, py, px + side * 8, py + 2, 3);
  thick(px - side * 2, py - 4, px + side * 6, py - 9, 3);
}

// Relaxed closed eye  ∪  with lashes underneath (sleepy / shy)
void sleepEye(float dx, float dy) {
  arcR(dx, dy - 10, 18, 5, 20, 160);
  for (int a = 55; a <= 125; a += 35) {
    float c = cosf(a * DEG_TO_RAD), s = sinf(a * DEG_TO_RAD);
    thick(dx + c * 19, dy - 10 + s * 19, dx + c * 27, dy - 10 + s * 27, 3);
  }
}

// Squeezed eye  > <
void squeezeEye(float dx, float dy, float side) {
  float o = -side * 12;   // point toward the nose
  thick(dx + side * 14, dy - 12, dx + o, dy, 6);
  thick(dx + o, dy, dx + side * 14, dy + 12, 6);
}

// Cat nose: a small rounded upside-down triangle. Drawn as a triangle with thick
// edges (each thick() also puts a round dot on its ends), which rounds the corners.
void catNose(float x, float y, float k, uint16_t c) {
  float ax = x - 6 * k, bx = x + 6 * k, ty = y - 3.5f * k, by = y + 3 * k;
  cv->fillTriangle(X(ax), Y(ty), X(bx), Y(ty), X(x), Y(by), c);
  thick(ax, ty, bx, ty, 5 * k, c);
  thick(bx, ty, x, by, 5 * k, c);
  thick(x, by, ax, ty, 5 * k, c);
  cv->fillCircle(X(x - 2.5f * k), Y(y - 3 * k), L(1.6f * k), C_WHITE);   // shine
}

void nose(float extraY = 0) { catNose(0, NY + twitch + extraY, 1.0f, C_NOSE); }

// ω mouth
void mouthW(float y = MY) {
  thick(0, NY + 6 + twitch, 0, y, 2.5f);
  arcR(-7, y, 7, 2.5f, 0, 180);
  arcR(7, y, 7, 2.5f, 0, 180);
}

void mouthOpen(float r, float y = MY) {
  thick(0, NY + 6 + twitch, 0, y, 2.5f);
  arcR(0, y, r, r, 0, 180, C_MOUTH);
  cv->fillEllipse(X(0), Y(y + r * 0.62f), L(r * 0.5f), L(r * 0.28f), C_TONGUE);
}

void mouthFrown(float y = MY + 8) { arcR(0, y + 10, 12, 3, 210, 330); }

void whiskers(float spread = 0, float wig = 0) {
  for (int i = -1; i <= 1; i++) {
    float y0 = NY + 6 + i * 8, y1 = NY + 2 + i * (16 + spread) + wig + twitch;
    thick(-62, y0, -104, y1, 2.5f);
    thick(62, y0, 104, y1, 2.5f);
  }
}

void blush(float k = 1, uint16_t c = C_BLUSH) {
  cv->fillEllipse(X(-74), Y(14), L(17 * k), L(10 * k), c);
  cv->fillEllipse(X(74),  Y(14), L(17 * k), L(10 * k), c);
}

// Tabby stripes on the forehead (the classic cat "M" marking, simplified)
void foreheadStripes() {
  thick(0, -88, 0, -68, 5, C_STRIPE);
  thick(-15, -86, -11, -70, 5, C_STRIPE);
  thick(15, -86, 11, -70, 5, C_STRIPE);
}

// Standard cat base: forehead stripes, blush, whiskers, nose
void base(float blushK = 1, uint16_t blushC = C_BLUSH, float spread = 0, float wig = 0) {
  foreheadStripes();
  blush(blushK, blushC);
  whiskers(spread, wig);
  nose();
}

void brows(float tilt, float y = -50) {   // tilt>0 = angry (inner low), tilt<0 = sad (inner high)
  thick(-EX - 18, y - tilt, -EX + 16, y + tilt, 4);
  thick(EX + 18, y - tilt, EX - 16, y + tilt, 4);
}

// ---------- Expressions ----------
void e_smile(float t) {
  base();
  bigEye(-EX, EY, -1); bigEye(EX, EY, 1);
  mouthW();
}

void e_happy(float t) {
  CYf += sinf(t * 7) * 3;
  base(1.2f);
  happyEye(-EX, EY, -1); happyEye(EX, EY, 1);
  mouthOpen(12);
}

void e_laugh(float t) {
  CXf += sinf(t * 45) * 2; CYf += sinf(t * 9) * 3;
  base(1.2f, C_BLUSH, 4, sinf(t * 20) * 2);
  squeezeEye(-EX, EY, -1); squeezeEye(EX, EY, 1);
  mouthOpen(17);
  for (int k = 0; k < 2; k++) {
    float p = fmodf(t * 1.6f + k * 0.5f, 1.0f);
    tear(-(68 + p * 30), -26 + p * p * 60, 8 - p * 3);
    tear( (68 + p * 30), -26 + p * p * 60, 8 - p * 3);
  }
}

void e_love(float t) {
  base(1.2f);
  float pl = 1 + 0.12f * sinf(t * 9);
  for (int s = -1; s <= 1; s += 2) {
    heart(s * EX, EY, 46 * pl);
    cv->fillCircle(X(s * EX + 7 * pl), Y(EY - 9 * pl), L(4 * pl), C_WHITE);
  }
  mouthW();
  for (int k = 0; k < 2; k++) {
    float p = fmodf(t * 0.35f + k * 0.5f, 1.0f);
    float side = k ? 1 : -1;
    heart(side * 85 + sinf(t * 3 + k) * 6, 50 - p * 150, 16 * (1 - p * 0.4f));
  }
}

void e_kiss(float t) {
  base(1.3f);
  happyEye(-EX, EY, -1); happyEye(EX, EY, 1);
  arcR(3, MY - 2, 6, 3, 270, 450); arcR(3, MY + 10, 6, 3, 270, 450);   // "3" lips
  float p = fmodf(t * 0.6f, 1.0f);
  heart(22 + p * 60, MY - p * 110, 12 + p * 16);
}

void e_wink(float t) {
  base();
  bigEye(-EX, EY, -1);
  happyEye(EX, EY, 1);
  float w = sinf(t * 5) * 2;
  cv->fillEllipse(X(w), Y(MY + 10), L(8), L(10), C_TONGUE);
  thick(w, MY + 4, w, MY + 14, 2, C_HEART);
  mouthW();
}

void e_surprised(float t) {
  base(0.8f, C_BLUSH, -6);
  arcR(-EX, EY - 32, 16, 4, 220, 320); arcR(EX, EY - 32, 16, 4, 220, 320);
  bigEye(-EX, EY, -1, 22, 27); bigEye(EX, EY, 1, 22, 27);
  float o = sinf(t * 4) * 2;
  thick(0, NY + 6 + twitch, 0, MY - 2, 2.5f);
  cv->fillEllipse(X(0), Y(MY + 8), L(8 + o), L(10 + o), C_MOUTH);
}

void e_starstruck(float t) {
  base(1.2f);
  float pr = 1 + 0.1f * sinf(t * 8);
  star(-EX, EY, 26 * pr, t * 1.5f); star(EX, EY, 26 * pr, -t * 1.5f);
  mouthOpen(13);
  twinkle(-85, -55, 12 * fabsf(sinf(t * 3)));
  twinkle(85, -55, 12 * fabsf(sinf(t * 3 + 2)));
  twinkle(-30, -90, 9 * fabsf(sinf(t * 3 + 4)));
  twinkle(30, -90, 9 * fabsf(sinf(t * 3 + 1)));
}

void e_sleepy(float t) {
  CYf += sinf(t * 1.2f) * 3;
  base(0.9f);
  sleepEye(-EX, EY + 6); sleepEye(EX, EY + 6);
  mouthW();
  // nose bubble grows and pops
  float p = fmodf(t * 0.3f, 1.0f);
  if (p < 0.9f) {
    float r = 4 + p * 16;
    cv->fillCircle(X(14 + r * 0.7f), Y(NY + 2 - r * 0.2f), L(r), C_BUBBLE);
    cv->fillCircle(X(14 + r * 0.7f + r * 0.35f), Y(NY + 2 - r * 0.55f), L(r * 0.22f), C_WHITE);
  }
  cv->setTextColor(C_INK);
  for (int k = 0; k < 3; k++) {
    float q = fmodf(t * 0.35f + k / 3.0f, 1.0f);
    int sz = (int)((1.5f + q * 2.5f) * S); if (sz < 1) sz = 1;
    cv->setTextSize(sz);
    cv->setCursor(X(40 + q * 35), Y(-55 - q * 40));
    cv->print('Z');
  }
}

void e_shy(float t) {
  lookX = 0; lookY = 0;
  CYf += sinf(t * 2) * 2;
  base(1.35f + 0.15f * sinf(t * 4));
  sleepEye(-EX, EY + 6); sleepEye(EX, EY + 6);
  mouthW(MY - 2);
  float p = fmodf(t * 0.5f, 1.0f);
  heart(80 + sinf(t * 4) * 4, -40 - p * 45, 13 * (1 - p * 0.5f));
}

void e_sad(float t) {
  lookX = 0; lookY = 4;
  base(0.8f, C_BLUSH, 6);
  brows(-5, -48);
  bigEye(-EX, EY, -1, 20, 22); bigEye(EX, EY, 1, 20, 22);
  // extra watery shine
  cv->fillCircle(X(-EX - 6), Y(EY + 10), L(4), C_WHITE);
  cv->fillCircle(X(EX - 6), Y(EY + 10), L(4), C_WHITE);
  mouthFrown();
  float p = fmodf(t * 0.45f, 1.0f);
  tear(-EX - 10, EY + 18 + p * 70, 7);
}

void e_cry(float t) {
  CYf += sinf(t * 12) * 1.5f;
  base(1.0f, C_BLUSH, 6);
  thick(-EX + 6, EY + 6, -EX + 2, 125, 11, C_TEAR); thick(EX - 6, EY + 6, EX - 2, 125, 11, C_TEAR);
  for (int k = 0; k < 2; k++) {
    float p = fmodf(t * 1.2f + k * 0.5f, 1.0f);
    cv->fillCircle(X(-EX + 4), Y(EY + 10 + p * 100), L(7), C_TEAR);
    cv->fillCircle(X(EX - 4),  Y(EY + 10 + p * 100), L(7), C_TEAR);
  }
  brows(-5, -46);
  happyEye(-EX, EY + 4, -1); happyEye(EX, EY + 4, 1);
  float wy = sinf(t * 10) * 3;
  thick(0, NY + 6 + twitch, 0, MY, 2.5f);
  cv->fillEllipse(X(0), Y(MY + 10), L(16), L(11 + wy), C_MOUTH);
  cv->fillEllipse(X(0), Y(MY + 16 + wy * 0.6f), L(8), L(4), C_TONGUE);
}

void e_angry(float t) {
  float k = 0.5f + 0.5f * sinf(t * 4);
  CXf += sinf(t * 55) * 2;
  base(1.2f + 0.2f * k, lerp565(C_BLUSH, C_ANGRY, k), -4, sinf(t * 30) * 3);
  brows(8, -42);
  bigEye(-EX, EY + 4, -1, 16, 16, false); bigEye(EX, EY + 4, 1, 16, 16, false);
  mouthFrown();
  vein(75, -65, 9 * (1 + 0.2f * sinf(t * 10)));
}

void e_dizzy(float t) {
  CXf += sinf(t * 2.5f) * 6; CYf += cosf(t * 2.5f) * 4;
  base(1.0f, C_BLUSH, 0, sinf(t * 5) * 4);
  spiral(-EX, EY, 20, t * 6); spiral(EX, EY, 20, -t * 6);
  thick(0, NY + 6 + twitch, 0, MY, 2.5f);
  for (int i = 0; i < 7; i++) {
    float x0 = -21 + i * 6, x1 = x0 + 6;
    thick(x0, MY + 4 + sinf(x0 * 0.35f + t * 6) * 4, x1, MY + 4 + sinf(x1 * 0.35f + t * 6) * 4, 3);
  }
  for (int k = 0; k < 3; k++) {
    float a = t * 3 + k * 2.094f;
    star(cosf(a) * 50, -78 + sinf(a) * 10, 9, t * 4);
  }
}

void e_nervous(float t) {
  lookX = (fmodf(t, 1.2f) < 0.6f) ? -7 : 7; lookY = 0;
  base(1.0f, C_BLUSH, 3, sinf(t * 25) * 1.5f);
  brows(-4, -48);
  bigEye(-EX, EY, -1, 18, 21); bigEye(EX, EY, 1, 18, 21);
  thick(0, NY + 6 + twitch, 0, MY - 2, 2.5f);
  for (int i = 0; i < 6; i++) {     // wobbly zig-zag mouth
    float x0 = -18 + i * 6, x1 = x0 + 6;
    float j = sinf(t * 20) * 1.5f;
    thick(x0, MY + 4 + ((i & 1) ? -3 : 3) + j, x1, MY + 4 + ((i & 1) ? 3 : -3) + j, 2.5f);
  }
  float p = fmodf(t * 0.4f, 1.0f);
  tear(88, -50 + p * 40, 9);
}

void e_suspicious(float t) {
  lookX = sinf(t * 1.3f) * 9; lookY = 0;
  base(0.8f);
  bigEye(-EX, EY, -1, 20, 23, false); bigEye(EX, EY, 1, 20, 23, false);
  // heavy lids: cover the top of both eyes
  cv->fillRect(X(-EX - 32), Y(EY - 30), L(64), L(26), C_FACE);
  cv->fillRect(X(EX - 32),  Y(EY - 30), L(64), L(20), C_FACE);
  thick(-EX - 24, EY - 4, -EX + 24, EY - 4, 4);
  thick(EX - 24, EY - 10, EX + 24, EY - 10, 4);
  thick(-10, MY + 4, 12, MY, 3);
}

void e_fish(float t) {   // munching a fish, head first; the tail stays till last
  base(1.2f + 0.15f * fabsf(sinf(t * 8)));
  happyEye(-EX, EY, -1); happyEye(EX, EY, 1);
  float p = fmodf(t * 0.25f, 1.0f);
  float len = 62 * (1 - p) + 8;               // fish body gets shorter as it is eaten
  float chew = fabsf(sinf(t * 8)) * 4;
  float mx = 4, my = MY + 8;
  float tx = mx + len;                         // where the tail starts
  cv->fillTriangle(X(tx - 3), Y(my), X(tx + 15), Y(my - 11), X(tx + 15), Y(my + 11), C_FISH_D);   // tail
  cv->fillEllipse(X(mx + len * 0.5f), Y(my), L(len * 0.5f + 2), L(9), C_FISH);                    // body
  if (len > 26) thick(tx - 10, my - 6, tx - 10, my + 6, 2, C_FISH_D);                              // stripe
  if (p < 0.12f) {                             // whole fish still shows its eye before the first bite
    cv->fillCircle(X(mx + 9), Y(my - 2), L(3), C_WHITE);
    cv->fillCircle(X(mx + 9), Y(my - 2), L(1.5f), C_INK);
  }
  // chewing mouth over the fish's front end
  cv->fillEllipse(X(0), Y(MY + 4), L(10), L(5 + chew), C_MOUTH);
  thick(0, NY + 6 + twitch, 0, MY - 1, 2.5f);
  // a happy little heart floats up
  float q = fmodf(t * 0.5f, 1.0f);
  heart(-82 + sinf(t * 3) * 4, -30 - q * 50, 12 * (1 - q * 0.5f));
}

struct Expr { const char *name; void (*draw)(float); };
Expr EXPR[] = {
  {"Smile", e_smile},         {"Happy", e_happy},           {"Laugh", e_laugh},
  {"Love", e_love},           {"Kiss", e_kiss},             {"Wink", e_wink},
  {"Surprised", e_surprised}, {"Star-struck", e_starstruck}, {"Sleepy", e_sleepy},
  {"Shy", e_shy},             {"Sad", e_sad},               {"Cry", e_cry},
  {"Angry", e_angry},         {"Dizzy", e_dizzy},           {"Nervous", e_nervous},
  {"Suspicious", e_suspicious}, {"Fish", e_fish},
};
const int NUM_EXPR = sizeof(EXPR) / sizeof(EXPR[0]);
const int SLEEPY_INDEX = 8;

// ---------- State ----------
Mode mode = M_FACES;
Preferences prefs;
int  cur = 0;
bool autoMode = true, analogClock = true;
unsigned long switchedAt = 0, ringUntil = 0, modeAt = 0;
unsigned long nextBlink = 0, blinkStart = 0, nextLook = 0, nextTwitch = 0, twitchStart = 0;
float lookTX = 0, lookTY = 0;

// timer
int tmrSel = 1;                                   // index into TIMER_OPTS
unsigned long tmrTotal = 0, tmrEnd = 0, tmrLeftAtPause = 0, lastSetPress = 0;
bool tmrPaused = false;

// weather (filled in by a background task)
volatile bool wxValid = false;
volatile bool wxWanted = false;                     // set when WiFi comes on: fetch the weather once
volatile float wxTemp = 0;
char wxCode[4] = "";                                // OpenWeatherMap icon code, e.g. "10d"

// button
bool btnDown = false;
unsigned long holdMs = 0;

void setBacklight(uint8_t v) {
  if (TFT_BL >= 0) analogWrite(TFT_BL, v);   // displays without a BLK pin are always fully lit
}

void setExpr(int i, bool save) {
  cur = (i % NUM_EXPR + NUM_EXPR) % NUM_EXPR;
  switchedAt = millis();
  lookX = lookY = lookTX = lookTY = 0;
  setBacklight(cur == SLEEPY_INDEX ? BL_SLEEPY : BL_NORMAL);
  Serial.printf("Expression %d: %s\n", cur, EXPR[cur].name);
  if (save) prefs.putUChar("expr", cur);
}

void setMode(Mode m) {
  mode = m;
  modeAt = millis();
  setBacklight(BL_NORMAL);
  if (m == M_FACES)     setExpr(cur, false);
  if (m == M_TIMER_SET) lastSetPress = millis();
  if (m == M_TIMER_DONE) { setExpr(7, false); setBacklight(BL_NORMAL); }   // Star-struck
  if (m == M_COLOUR) switchedAt = millis();                                // pop the preview face in
  const char *names[] = {"FACES", "TIMER (set)", "TIMER (running)", "TIMER (done)", "STOPWATCH", "CLOCK", "COLOUR"};
  Serial.printf("Mode: %s\n", names[m]);
}

// ---------- Button ----------

bool isPressed() {
  return digitalRead(BTN_PIN) == LOW || digitalRead(FACE_BTN) == LOW;
}

// short = tap, long = held 0.7..3 s then released, vlong = held 3 s (fires while held)
Ev readButton(unsigned long now) {
  static bool stable = false, last = false, vlongDone = false;
  static unsigned long changedAt = 0, pressAt = 0;
  bool raw = isPressed();
  if (raw != stable && now - changedAt > 30) { stable = raw; changedAt = now; }   // debounce
  Ev ev = EV_NONE;
  if (stable && !last) { pressAt = now; vlongDone = false; }
  if (stable && last && !vlongDone && now - pressAt > 3000) { vlongDone = true; ev = EV_VLONG; }
  if (!stable && last && !vlongDone) ev = (now - pressAt >= 700) ? EV_LONG : EV_SHORT;
  last = stable;
  btnDown = stable;
  holdMs = (stable && !vlongDone) ? now - pressAt : 0;
  return ev;
}

void startPortal(unsigned long now, bool failed);
void forgetWifi();

void handleSerial() {
  if (!Serial.available()) return;
  int c = Serial.peek();
  if (c == 'w' || c == 'W' || c == 's' || c == 'S') {
    while (Serial.available()) Serial.read();
    if (c == 'w' || c == 'W') forgetWifi(); else startPortal(millis(), false);
    return;
  }
  bool isNum = (c >= '0' && c <= '9');
  int n = isNum ? Serial.parseInt() : -1;   // ignore stray non-numeric input
  while (Serial.available()) Serial.read();
  if (isNum && n >= 0 && n < NUM_EXPR) { autoMode = false; cur = n; setMode(M_FACES); prefs.putUChar("expr", cur); }
}

// ---------- Life (blink / look / twitch) ----------
void updateLife(unsigned long now) {
  if (now > nextBlink) { blinkStart = now; nextBlink = now + random(2000, 5500); }
  float bp = (now - blinkStart) / 160.0f;
  blinkAmt = bp < 1 ? 1 - fabsf(bp * 2 - 1) : 0;

  if (now > nextLook) {
    nextLook = now + random(700, 3000);
    if (random(10) < 4) { lookTX = 0; lookTY = 0; }
    else { lookTX = random(-8, 9); lookTY = random(-4, 5); }
  }
  lookX += (lookTX - lookX) * 0.25f;
  lookY += (lookTY - lookY) * 0.25f;

  if (now > nextTwitch) { twitchStart = now; nextTwitch = now + random(2500, 6000); }
  float tp = (now - twitchStart) / 450.0f;
  twitch = tp < 1 ? -fabsf(sinf(tp * 3 * PI)) * 3 : 0;
}

// ---------- Screen helpers (absolute pixel coordinates) ----------

// ring arc, degrees: 0 = 3 o'clock, clockwise; 270 = 12 o'clock
void ring(float a0, float a1, int ro, int ri, uint16_t c) {
  if (a1 <= a0) return;
  while (a0 >= 360) { a0 -= 360; a1 -= 360; }
  int pad = CANVAS_Y > 2 ? CANVAS_Y : 2;          // keep the ring inside the canvas rows
  ro -= pad; ri -= pad;
  if (a1 > 360) { cv->fillArc(120, CY0, ro, ri, a0, 360, c); cv->fillArc(120, CY0, ro, ri, 0, a1 - 360, c); }
  else cv->fillArc(120, CY0, ro, ri, a0, a1, c);
}

void textC(const char *s, int cx, int cy, int size, uint16_t c) {
  int w = strlen(s) * 6 * size - size;
  cv->setTextSize(size);
  cv->setTextColor(c);
  cv->setCursor(cx - w / 2, cy - 4 * size);
  cv->print(s);
}

// 7-segment digit with rounded segments; d < 0 draws a dash
const uint8_t SEG[10] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F};
void seg7(int x, int y, int w, int h, int t, int d, uint16_t c) {
  uint8_t m = d < 0 ? 0x40 : SEG[d % 10];
  int r = t / 2, hh = h / 2;
  if (m & 0x01) cv->fillRoundRect(x + r, y, w - 2 * r, t, r, c);              // a
  if (m & 0x02) cv->fillRoundRect(x + w - t, y + r, t, hh - r, r, c);         // b
  if (m & 0x04) cv->fillRoundRect(x + w - t, y + hh, t, hh - r, r, c);        // c
  if (m & 0x08) cv->fillRoundRect(x + r, y + h - t, w - 2 * r, t, r, c);      // d
  if (m & 0x10) cv->fillRoundRect(x, y + hh, t, hh - r, r, c);                // e
  if (m & 0x20) cv->fillRoundRect(x, y + r, t, hh - r, r, c);                 // f
  if (m & 0x40) cv->fillRoundRect(x + r, y + hh - t / 2, w - 2 * r, t, r, c); // g
}

// "AB:CD" centred on cx; a/b < 0 = dashes; blankLead hides a leading zero
void digits4(int a, int b, int cx, int y, int w, int h, int t, uint16_t c, bool colon, bool blankLead) {
  int gap = w / 4, colW = t * 2;
  int total = 4 * w + 4 * gap + colW;
  int x = cx - total / 2;
  if (!(blankLead && a >= 0 && a < 10)) seg7(x, y, w, h, t, a < 0 ? -1 : a / 10, c);
  seg7(x + w + gap, y, w, h, t, a < 0 ? -1 : a % 10, c);
  int xc = x + 2 * w + 2 * gap;
  if (colon) {
    cv->fillCircle(xc + colW / 2, y + h * 0.3f, t * 0.6f, c);
    cv->fillCircle(xc + colW / 2, y + h * 0.7f, t * 0.6f, c);
  }
  seg7(xc + colW + gap, y, w, h, t, b < 0 ? -1 : b / 10, c);
  seg7(xc + colW + 2 * gap + w, y, w, h, t, b < 0 ? -1 : b % 10, c);
}

// ---------- Hold feedback ----------
void drawHoldFeedback() {
  if (holdMs < 700) return;
  if (mode == M_FACES || mode == M_STOPWATCH || mode == M_CLOCK) {   // 0.7 s = next mode, 3 s = auto/reset/WiFi setup
    float p = (holdMs - 700) / 2300.0f; if (p > 1) p = 1;
    ring(270, 270 + 360 * p, 119, 114, C_INK);
  } else {
    ring(0, 360, 119, 114, C_INK);
  }
}

// ---------- Timer ----------
unsigned long tmrLeft(unsigned long now) {
  if (tmrPaused) return tmrLeftAtPause;
  return (long)(tmrEnd - now) > 0 ? tmrEnd - now : 0;
}

void startCatTimer() {
  tmrTotal = TIMER_OPTS[tmrSel] * 60000UL;
  tmrEnd = millis() + tmrTotal;
  tmrPaused = false;
  setMode(M_TIMER_RUN);
  Serial.printf("Timer started: %d min\n", TIMER_OPTS[tmrSel]);
}

void drawTimerSet(unsigned long now) {
  textC("TIMER", 120, 50, 2, C_INK);
  int m = TIMER_OPTS[tmrSel];
  if (m >= 10) { seg7(72, 78, 42, 72, 10, m / 10, C_INK); seg7(126, 78, 42, 72, 10, m % 10, C_INK); }
  else seg7(99, 78, 42, 72, 10, m, C_INK);
  textC("MIN", 120, 168, 2, C_INK);
  for (int i = 0; i < 4; i++) cv->fillCircle(93 + i * 18, 192, i == tmrSel ? 5 : 3, i == tmrSel ? C_NOSE : C_GREY);
  textC("tap: change", 120, 210, 1, C_INK);
  // ring fills up while waiting to start
  float p = btnDown ? 0 : (now - lastSetPress) / (float)TIMER_START_DELAY; if (p > 1) p = 1;
  ring(0, 360, 119, 111, C_TRACK);
  ring(270, 270 + 360 * p, 119, 111, C_GREEN);
}

void drawTimerRun(unsigned long now) {
  unsigned long left = tmrLeft(now);
  float f = tmrTotal ? (float)left / tmrTotal : 0;
  bool blinkOff = tmrPaused && (now / 400) % 2;
  uint16_t c = f > 0.5f ? C_GREEN : f > 0.2f ? C_GOLD : C_ANGRY;
  if (left < 10000 && !tmrPaused && (now / 250) % 2) c = C_INK;      // last 10 s flash
  ring(0, 360, 119, 109, C_TRACK);
  if (!blinkOff) ring(270, 270 + 360 * f, 119, 109, c);
  textC("TIMER", 120, 50, 2, C_INK);
  unsigned long s = (left + 999) / 1000;
  if (!blinkOff) digits4(s / 60, s % 60, 120, 86, 34, 62, 9, C_INK, true, false);
  char b[16];
  if (tmrPaused) textC("PAUSED", 120, 172, 2, C_NOSE);
  else { snprintf(b, sizeof(b), "OF %d MIN", TIMER_OPTS[tmrSel]); textC(b, 120, 172, 2, C_INK); }
  textC(tmrPaused ? "tap: resume" : "tap: pause", 120, 200, 1, C_INK);
}

void drawTimerDone(unsigned long now) {
  ring(0, 360, 119, 109, ((now / 300) % 2) ? C_GOLD : C_HEART);
  cv->fillRoundRect(120 - 52, 184, 104, 28, 14, C_WHITE);
  textC("TIME UP!", 120, 198, 2, C_HEART);
}

// ---------- Stopwatch ----------
bool swRunning = false;
unsigned long swStart = 0, swAccum = 0;

unsigned long swElapsed(unsigned long now) { return swAccum + (swRunning ? now - swStart : 0); }

void drawStopwatch(unsigned long now) {
  unsigned long e = swElapsed(now);
  ring(0, 360, 119, 109, C_TRACK);
  ring(270, 270 + 360.0f * (e % 60000) / 60000.0f, 119, 109, swRunning ? C_NOSE : C_GREY);   // one lap per minute
  textC("STOPWATCH", 120, 50, 2, C_INK);
  unsigned long sec = e / 1000;
  if (sec < 3600) {
    digits4(sec / 60, sec % 60, 120, 78, 34, 62, 9, C_INK, true, false);
    int cs = (e / 10) % 100;                                  // hundredths
    seg7(98, 152, 18, 30, 5, cs / 10, C_NOSE);
    seg7(122, 152, 18, 30, 5, cs % 10, C_NOSE);
  } else {
    digits4(sec / 3600, (sec / 60) % 60, 120, 78, 34, 62, 9, C_INK, true, false);   // h:mm
    seg7(98, 152, 18, 30, 5, (sec % 60) / 10, C_NOSE);
    seg7(122, 152, 18, 30, 5, sec % 10, C_NOSE);
  }
  const char *hint = swRunning ? "tap: stop" : (e ? "tap: go  hold 3s: reset" : "tap: start");
  textC(hint, 120, 203, 1, C_INK);
}

// ---------- Colour menu ----------
void drawColour(unsigned long now) {
  float ts = (now - switchedAt) / 1000.0f;
  S = 1.0f - expf(-8 * ts) * cosf(14 * ts);
  CXf = 120; CYf = CY0 + sinf(now / 500.0f) * 2;
  if (S > 0.05f) e_smile(now / 1000.0f);
  textC("COLOUR", 120, 22, 2, C_INK);
  const char *n = THEME_NAMES[theme];
  int w = strlen(n) * 12 + 24;
  cv->fillRoundRect(120 - w / 2, 180, w, 28, 14, C_WHITE);
  cv->drawRoundRect(120 - w / 2, 180, w, 28, 14, C_INK);
  textC(n, 120, 194, 2, C_INK);
  for (int i = 0; i < NUM_THEMES; i++)
    cv->fillCircle(120 - (NUM_THEMES - 1) * 6 + i * 12, 220, i == theme ? 4 : 2, C_INK);
}

// ---------- Weather ----------
bool cfgSet(const char *s) { return s && s[0] && strncmp(s, "YOUR_", 5) != 0; }

String jsonVal(const String &p, const char *key) {
  String k = String("\"") + key + "\":";
  int i = p.indexOf(k);
  if (i < 0) return "";
  i += k.length();
  if (p[i] == '"') { int j = p.indexOf('"', i + 1); return p.substring(i + 1, j); }
  int j = i;
  while (j < (int)p.length() && (isdigit(p[j]) || p[j] == '-' || p[j] == '.')) j++;
  return p.substring(i, j);
}

void weatherTask(void *) {
  unsigned long last = 0, lastTry = 0;
  bool tried = false;
  for (;;) {
    // wxWanted is set each time WiFi is switched on; with WiFi always on, also refresh every 10 min
    bool due = wxWanted || (WIFI_ALWAYS_ON && millis() - last > WEATHER_EVERY_MS);
    bool retryOk = !tried || millis() - lastTry > 20000;          // after an error, wait 20 s
    if (WiFi.status() == WL_CONNECTED && due && retryOk) {
      tried = true; lastTry = millis();
      HTTPClient http;
      String city = wxCity;
      city.replace(" ", "%20");
      String url = String("http://api.openweathermap.org/data/2.5/weather?q=") + city +
                   "&units=metric&appid=" + OWM_KEY;
      http.setTimeout(5000);
      int code = -1;
      if (http.begin(url)) {
        code = http.GET();
        if (code == 200) {
          String p = http.getString();
          String ic = jsonVal(p, "icon");
          String t  = jsonVal(p, "temp");
          if (ic.length() >= 3 && t.length()) {
            strncpy(wxCode, ic.c_str(), 3); wxCode[3] = 0;
            wxTemp = t.toFloat();
            wxValid = true;
            wxWanted = false; tried = false; last = millis();
            Serial.printf("Weather: %s, %.1f C (icon %s)\n", jsonVal(p, "main").c_str(), wxTemp, wxCode);
          }
        } else {
          Serial.printf("Weather error %d (401 = API key not active yet / wrong)\n", code);
        }
        http.end();
      }
    }
    vTaskDelay(pdMS_TO_TICKS(2000));
  }
}

// weather icons, in face coordinates (needs S = 1, CXf = CYf = 120)
void sunI(float x, float y, float s) {
  for (int i = 0; i < 8; i++) {
    float a = i * 0.7854f;
    thick(x + cosf(a) * s * 0.58f, y + sinf(a) * s * 0.58f, x + cosf(a) * s * 0.82f, y + sinf(a) * s * 0.82f, s * 0.1f, C_GOLD);
  }
  cv->fillCircle(X(x), Y(y), L(s * 0.42f), C_GOLD);
}
void moonI(float x, float y, float s) {
  cv->fillCircle(X(x), Y(y), L(s * 0.48f), C_GOLD);
  cv->fillCircle(X(x + s * 0.24f), Y(y - s * 0.18f), L(s * 0.42f), C_FACE);
}
void cloudI(float x, float y, float s, uint16_t c) {
  cv->fillCircle(X(x - s * 0.42f), Y(y + s * 0.08f), L(s * 0.34f), c);
  cv->fillCircle(X(x + s * 0.05f), Y(y - s * 0.12f), L(s * 0.46f), c);
  cv->fillCircle(X(x + s * 0.48f), Y(y + s * 0.1f), L(s * 0.32f), c);
  cv->fillRoundRect(X(x - s * 0.76f), Y(y + s * 0.05f), L(s * 1.52f), L(s * 0.37f), L(s * 0.18f), c);
}
void wxIcon(float x, float y, float s) {
  int code = atoi(wxCode);
  bool night = wxCode[2] == 'n';
  switch (code) {
    case 1:  night ? moonI(x, y, s) : sunI(x, y, s); break;
    case 2:  night ? moonI(x + s * 0.3f, y - s * 0.3f, s * 0.75f) : sunI(x + s * 0.3f, y - s * 0.3f, s * 0.75f);
             cloudI(x - s * 0.1f, y + s * 0.12f, s * 0.85f, C_CLOUD); break;
    case 9: case 10:
             cloudI(x, y - s * 0.15f, s, C_GREY);
             for (int i = -1; i <= 1; i++) thick(x + i * s * 0.35f, y + s * 0.38f, x + i * s * 0.35f - s * 0.12f, y + s * 0.72f, s * 0.1f, C_TEAR);
             break;
    case 11: cloudI(x, y - s * 0.15f, s, C_GREY);
             cv->fillTriangle(X(x + s * 0.12f), Y(y + s * 0.2f), X(x - s * 0.18f), Y(y + s * 0.52f), X(x + s * 0.04f), Y(y + s * 0.5f), C_GOLD);
             cv->fillTriangle(X(x + s * 0.04f), Y(y + s * 0.44f), X(x + s * 0.2f), Y(y + s * 0.46f), X(x - s * 0.08f), Y(y + s * 0.85f), C_GOLD);
             break;
    case 13: cloudI(x, y - s * 0.15f, s, C_CLOUD);
             for (int i = -1; i <= 1; i++) cv->fillCircle(X(x + i * s * 0.35f), Y(y + s * 0.55f + (i & 1) * s * 0.12f), L(s * 0.09f), C_BUBBLE);
             break;
    case 50: for (int i = 0; i < 3; i++) thick(x - s * 0.7f, y - s * 0.3f + i * s * 0.3f, x + s * 0.7f, y - s * 0.3f + i * s * 0.3f, s * 0.12f, C_GREY);
             break;
    default: cloudI(x, y, s, C_CLOUD); break;     // 03, 04 = clouds
  }
}

void tempText(int x, int cy, int size, uint16_t c) {      // left edge x, vertically centred on cy
  char b[8];
  snprintf(b, sizeof(b), "%d", (int)lroundf(wxTemp));
  cv->setTextSize(size); cv->setTextColor(c);
  cv->setCursor(x, cy - 4 * size); cv->print(b);
  int dx = x + strlen(b) * 6 * size + size;
  cv->drawCircle(dx + size, cy - 3 * size, size + 1, c);
  cv->drawCircle(dx + size, cy - 3 * size, size, c);
}

// ---------- Clock ----------
void hand(float deg, float len, float tail, float th, uint16_t c) {
  float a = deg * DEG_TO_RAD, sx = sinf(a), cy = -cosf(a);
  thick(-sx * tail, -cy * tail, sx * len, cy * len, th, c);
}

extern bool wifiOn, portalOn, portalFailed;
extern unsigned long portalCloseAt;

void drawClockStatus(bool ok) {
  if (ok) return;
  if (!wifiSsid[0]) textC("hold 3 s: WiFi setup", 120, 205, 1, C_INK);
  else if (!wifiOn) textC("no WiFi: hold 3 s", 120, 205, 1, C_INK);
  else if (WiFi.status() != WL_CONNECTED) textC("connecting WiFi...", 120, 205, 1, C_INK);
  else textC("getting time...", 120, 205, 1, C_INK);
}

void dateText(struct tm &t, char *b, size_t n, const char *fmt) {
  strftime(b, n, fmt, &t);
  for (char *p = b; *p; p++) *p = toupper(*p);
}

void drawDigital(struct tm &t, bool ok, unsigned long now) {
  ring(0, 360, 119, 113, C_TRACK);
  if (ok) ring(270, 270 + 6 * (t.tm_sec + 1), 119, 113, C_NOSE);       // seconds ring
  int h = -1, m = -1;
  if (ok) { h = CLOCK_24H ? t.tm_hour : (t.tm_hour + 11) % 12 + 1; m = t.tm_min; }
  digits4(h, m, 120, 88, 34, 62, 9, C_INK, (now / 500) % 2 == 0 || !ok, !CLOCK_24H);
  if (ok) {
    char b[20];
    dateText(t, b, sizeof(b), "%a %d %b");
    textC(b, 120, 172, 2, C_INK);
    if (!CLOCK_24H) textC(t.tm_hour < 12 ? "AM" : "PM", 120, 195, 2, C_NOSE);
  }
  if (wxValid) { wxIcon(-24, -62, 26); tempText(122, 58, 3, C_INK); }
  drawClockStatus(ok);
}

void drawAnalog(struct tm &t, bool ok, unsigned long now) {
  for (int i = 0; i < 60; i++) {
    float a = i * 6 * DEG_TO_RAD, sx = sinf(a), cy = -cosf(a);
    bool hr = i % 5 == 0;
    float r0 = hr ? 95 : 103;
    thick(sx * r0, cy * r0, sx * 109, cy * 109, hr ? 4 : 1.5f, hr ? C_INK : lerp565(C_FACE, C_INK, 0.4f));
  }
  textC("12", 120, 40, 2, C_INK);
  textC("3", 200, 120, 2, C_INK);
  textC("6", 120, 200, 2, C_INK);
  textC("9", 40, 120, 2, C_INK);
  if (ok) {
    char b[12];
    dateText(t, b, sizeof(b), "%d %b");
    textC(b, 120, 72, 2, C_INK);
  }
  if (wxValid) { wxIcon(-16, 50, 16); tempText(126, 170, 2, C_INK); }
  if (ok) {
    float sec = t.tm_sec, mn = t.tm_min + sec / 60.0f, hr = (t.tm_hour % 12) + mn / 60.0f;
    hand(hr * 30, 50, 8, 7, C_INK);
    hand(mn * 6, 80, 10, 5, C_INK);
    hand(sec * 6, 92, 16, 2, C_ORANGE);
    float a = sec * 6 * DEG_TO_RAD;
    cv->fillCircle(X(sinf(a) * 92), Y(-cosf(a) * 92), 4, C_ORANGE);
  }
  catNose(0, 1, 1.4f, C_NOSE);                            // cat-nose centre cap
  drawClockStatus(ok);
}

// Shown while the "Cat Buddy Setup" hotspot is open
void drawSetup(unsigned long now) {
  ring(0, 360, 119, 113, C_TRACK);
  if (portalCloseAt) {
    textC("SAVED!", 120, 100, 3, C_NOSE);
    textC("connecting...", 120, 140, 2, C_INK);
    return;
  }
  textC("WIFI SETUP", 120, 52, 2, C_NOSE);
  if (portalFailed) textC("wrong password? try again", 120, 76, 1, C_ORANGE);
  textC("On your phone,", 120, 98, 2, C_INK);
  textC("join WiFi:", 120, 120, 2, C_INK);
  uint16_t hi = ((now / 600) % 2) ? C_INK : C_NOSE;      // gently blinking network name
  textC("Cat Buddy", 120, 150, 3, hi);
  textC("Setup", 120, 176, 3, hi);
  textC("then fill in the page", 120, 204, 1, C_INK);
}

void drawClock(unsigned long now) {
  S = 1; CXf = 120; CYf = CY0;
  if (portalOn) { drawSetup(now); return; }
  struct tm t;
  bool ok = getLocalTime(&t, 0);
  if (analogClock) drawAnalog(t, ok, now); else drawDigital(t, ok, now);
}

// ---------- WiFi: switch on, sync time + weather, switch off (saves battery) ----------
bool wifiOn = false, wifiSetupDone = false, weatherEnabled = false;
volatile bool timeSynced = false;              // set by the SNTP callback when the clock is set
unsigned long wifiOnAt = 0, nextWifiAt = 4500; // first sync 4.5 s after boot, once the face shows

void onTimeSync(struct timeval *) { timeSynced = true; }

void wifiSwitchOn(unsigned long now) {
  Serial.printf("WiFi on (%s)... free heap %u\n", wifiSsid, ESP.getFreeHeap());
  WiFi.mode(WIFI_STA);
  WiFi.setTxPower(WIFI_TX_POWER);
  WiFi.setAutoReconnect(true);
  WiFi.begin(wifiSsid, wifiPass);
  WiFi.setTxPower(WIFI_TX_POWER);
  timeSynced = false;
  configTzTime(TZ_INFO, "pool.ntp.org", "time.google.com");   // (re)starts an NTP sync
  if (!wifiSetupDone) {
    wifiSetupDone = true;
    sntp_set_time_sync_notification_cb(onTimeSync);
    if (cfgSet(OWM_KEY)) xTaskCreate(weatherTask, "weather", 8192, NULL, 1, NULL);
  }
  weatherEnabled = cfgSet(OWM_KEY) && wxCity[0];
  wxWanted = weatherEnabled;
  wifiOn = true;
  wifiOnAt = now;
}

void wifiSwitchOff(unsigned long now, unsigned long nextIn, const char *why) {
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  wifiOn = false;
  nextWifiAt = now + nextIn;
  Serial.printf("WiFi off (%s), next sync in %lu min\n", why, nextIn / 60000);
}

// ---------- WiFi setup hotspot ----------
// With no WiFi saved, the cat opens its own network "Cat Buddy Setup". Joining it with a
// phone pops up a page (like cafe WiFi) to pick the home WiFi, type its password and city.
const char *SETUP_AP = "Cat Buddy Setup";
const unsigned long PORTAL_TIMEOUT_MS = 15UL * 60 * 1000;   // close the hotspot after 15 min unused
WebServer web(80);
DNSServer dns;
bool portalOn = false, portalFailed = false, portalRoutes = false, backToFaces = false;
unsigned long portalAt = 0, portalCloseAt = 0, syncSeenAt = 0;
String nearbyList;                                         // nearby networks, as tappable HTML

String htmlEsc(const char *in) {
  String o;
  for (const char *c = in; *c; c++) {
    if (*c == '&') o += "&amp;"; else if (*c == '<') o += "&lt;"; else if (*c == '>') o += "&gt;";
    else if (*c == '"') o += "&quot;"; else if (*c == '\'') o += "&#39;"; else o += *c;
  }
  return o;
}

const char PAGE_HEAD[] PROGMEM = "<!DOCTYPE html><html><head><meta charset='utf-8'>"
  "<meta name='viewport' content='width=device-width,initial-scale=1'><title>Cat Buddy</title><style>"
  "body{font-family:sans-serif;background:#ffe4ec;margin:0;padding:20px;color:#4a2b38}"
  ".c{max-width:380px;margin:auto;background:#fff;border-radius:18px;padding:22px;box-shadow:0 4px 18px #0002}"
  "h1{margin:0 0 6px;font-size:24px;text-align:center}p{line-height:1.4}"
  "label{display:block;margin:14px 0 4px;font-weight:bold}"
  "input[type=text],input[type=password]{width:100%;box-sizing:border-box;font-size:17px;padding:11px;border:2px solid #f3a6bd;border-radius:10px}"
  "button{width:100%;margin-top:20px;padding:14px;font-size:18px;border:0;border-radius:12px;background:#e75a86;color:#fff;font-weight:bold}"
  ".n{display:inline-block;margin:4px 4px 0 0;padding:7px 11px;background:#ffe4ec;border-radius:16px;color:#4a2b38;text-decoration:none}"
  ".e{background:#fff1d6;border-radius:10px;padding:10px}.s{font-size:14px;color:#8a6a76}.r{font-weight:normal}"
  "</style></head><body><div class=c><h1>=^.^= Cat Buddy</h1>";

void portalPage() {
  String h = FPSTR(PAGE_HEAD);
  h += "<p style='text-align:center'>Connect me to your WiFi so I can show the time and weather.</p>";
  if (portalFailed)
    h += String("<p class=e>I couldn't join <b>") + htmlEsc(wifiSsid) + "</b>. Please check the password and try again.</p>";
  h += "<form method=post action=/save><label for=s>WiFi name</label>"
       "<input type=text id=s name=s maxlength=32 required autocapitalize=none autocorrect=off value='";
  h += htmlEsc(wifiSsid);
  h += "'>";
  if (nearbyList.length()) h += "<div class=s>Tap yours:<br>" + nearbyList + "</div>";
  h += "<label for=p>WiFi password</label><input type=password id=p name=p maxlength=63>"
       "<label class=r><input type=checkbox onclick=\"p.type=this.checked?'text':'password'\"> show password</label>"
       "<label for=c>Your city (for the weather)</label>"
       "<input type=text id=c name=c maxlength=40 placeholder='e.g. Kochi' value='";
  h += htmlEsc(wxCity);
  h += "'><button>Save</button></form></div></body></html>";
  web.send(200, "text/html", h);
}

void forgetWifi();
void portalSave() {
  String ss = web.arg("s"), pw = web.arg("p"), city = web.arg("c");
  ss.trim(); city.trim();
  if (ss.length() == 0 || ss.length() > 32 || pw.length() > 63 || city.length() > 40) {
    web.send(400, "text/html", String(FPSTR(PAGE_HEAD)) + "<p>Please fill in the WiFi name (and keep it short). <a href='/'>Back</a></p></div></body></html>");
    return;
  }
  strlcpy(wifiSsid, ss.c_str(), sizeof(wifiSsid));
  strlcpy(wifiPass, pw.c_str(), sizeof(wifiPass));
  strlcpy(wxCity, city.c_str(), sizeof(wxCity));
  prefs.putString("ssid", wifiSsid);
  prefs.putString("pass", wifiPass);
  prefs.putString("city", wxCity);
  wxValid = false;                                  // new city: fetch fresh weather
  web.send(200, "text/html", String(FPSTR(PAGE_HEAD)) +
    "<p style='text-align:center;font-size:20px'>Saved! &#128571;</p>"
    "<p>I'm joining <b>" + htmlEsc(wifiSsid) + "</b> now. Watch my screen: the clock shows the time when it works.</p>"
    "<p class=s>You can close this page. Your phone goes back to your normal WiFi.</p></div></body></html>");
  Serial.printf("WiFi setup saved: '%s', city '%s'\n", wifiSsid, wxCity);
  portalCloseAt = millis() + 2500;                  // let the page reach the phone first
  portalFailed = false;
  backToFaces = true; syncSeenAt = 0; timeSynced = false;
}

void portalRedirect() {                             // any other address: show the setup page
  web.sendHeader("Location", "http://192.168.4.1/", true);
  web.send(302, "text/plain", "");
}

void startPortal(unsigned long now, bool failed) {
  if (portalOn) return;
  if (wifiOn) { WiFi.disconnect(true); wifiOn = false; }
  portalFailed = failed;
  setMode(M_CLOCK);                                 // the clock screen shows the setup steps
  Serial.println("WiFi setup: join the 'Cat Buddy Setup' network with a phone");
  WiFi.mode(WIFI_AP_STA);
  WiFi.setTxPower(WIFI_TX_POWER);
  int n = WiFi.scanNetworks();                      // nearby networks for the page (~2 s)
  nearbyList = "";
  int shown = 0;
  for (int i = 0; i < n && shown < 12; i++) {
    String name = WiFi.SSID(i);
    if (!name.length() || nearbyList.indexOf(">" + htmlEsc(name.c_str()) + "<") >= 0) continue;
    String e = htmlEsc(name.c_str());
    nearbyList += "<a class=n href='#' onclick=\"s.value=this.textContent;p.focus();return false\">" + e + "</a>";
    shown++;
  }
  WiFi.scanDelete();
  WiFi.softAP(SETUP_AP);
  WiFi.setTxPower(WIFI_TX_POWER);
  dns.start(53, "*", WiFi.softAPIP());
  if (!portalRoutes) {
    web.on("/", portalPage);
    web.on("/save", HTTP_POST, portalSave);
    web.onNotFound(portalRedirect);
    portalRoutes = true;
  }
  web.begin();
  portalOn = true; portalAt = millis(); portalCloseAt = 0;
  Serial.printf("Setup hotspot open (%d networks nearby), page at http://%s, TX power %d (x0.25 dBm)\n",
                n, WiFi.softAPIP().toString().c_str(), (int)WiFi.getTxPower());
}

void stopPortal(unsigned long now, const char *why) {
  web.stop();
  dns.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_OFF);
  portalOn = false; portalCloseAt = 0;
  Serial.printf("Setup hotspot closed (%s)\n", why);
}

void forgetWifi() {
  if (portalOn) stopPortal(millis(), "forget");
  if (wifiOn) wifiSwitchOff(millis(), 0, "forget");
  wifiSsid[0] = 0; wifiPass[0] = 0;
  prefs.remove("ssid"); prefs.remove("pass");
  Serial.println("Saved WiFi forgotten. The setup hotspot opens on the next start (or type s).");
}

void loadWifiSettings() {
  strlcpy(wifiSsid, prefs.getString("ssid", "").c_str(), sizeof(wifiSsid));
  strlcpy(wifiPass, prefs.getString("pass", "").c_str(), sizeof(wifiPass));
  String city = prefs.getString("city", "");
  if (!city.length() && cfgSet(SECRET_OWM_CITY)) city = SECRET_OWM_CITY;
  strlcpy(wxCity, city.c_str(), sizeof(wxCity));
  Serial.printf("Saved WiFi: %s, city: %s, weather key: %s\n", wifiSsid[0] ? wifiSsid : "(none)",
                wxCity[0] ? wxCity : "(none)", cfgSet(OWM_KEY) ? "set" : "missing");
}

void wifiTick(unsigned long now) {
  if (portalOn) {
    dns.processNextRequest();
    web.handleClient();
    if (portalCloseAt && (long)(now - portalCloseAt) >= 0) { stopPortal(now, "saved"); nextWifiAt = now; }
    else if (!portalCloseAt && now - portalAt > PORTAL_TIMEOUT_MS) {
      stopPortal(now, "15 min timeout");
      nextWifiAt = now + 10UL * 60 * 1000;
    }
    return;
  }
  if (!wifiSsid[0]) {
    static bool offered = false;                    // open the setup hotspot once, 3 s after boot
    if (!offered && now > 3000) { offered = true; startPortal(now, false); }
    return;
  }
  if (!wifiOn) {
    if ((long)(now - nextWifiAt) >= 0) wifiSwitchOn(now);
    return;
  }
  if (WIFI_ALWAYS_ON) return;                                   // stays connected (auto-reconnect)
  if (timeSynced && !wxWanted) wifiSwitchOff(now, WIFI_RESYNC_MS, "time and weather synced");
  else if (now - wifiOnAt > 60000) {
    bool justSaved = backToFaces && !timeSynced;
    wifiSwitchOff(now, timeSynced ? WIFI_RESYNC_MS : 10UL * 60 * 1000, "gave up after 60 s");
    if (justSaved) { backToFaces = false; startPortal(now, true); }   // probably a wrong password
  }
}

// Auto mode only picks cheerful faces, never the same one twice in a row.
// Sad, Cry, Angry, Dizzy, Nervous and Suspicious (10..15) still show up when you tap through.
const int HAPPY_FACES[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 16};
const int NUM_HAPPY = sizeof(HAPPY_FACES) / sizeof(HAPPY_FACES[0]);
int pickAutoFace() {
  int n;
  do { n = HAPPY_FACES[random(NUM_HAPPY)]; } while (n == cur);
  return n;
}

const char *resetReasonText() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON:  return "power on";
    case ESP_RST_SW:       return "software restart";
    case ESP_RST_PANIC:    return "CRASH (panic)";
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT:      return "CRASH (watchdog)";
    case ESP_RST_BROWNOUT: return "BROWNOUT (power supply dipped)";
    case ESP_RST_USB:      return "USB reset";
    default:               return "other";
  }
}

void setup() {
  Serial.begin(115200);
  Serial.setTimeout(20);
  pinMode(BTN_PIN, INPUT_PULLUP);
  pinMode(FACE_BTN, INPUT_PULLUP);
  if (TFT_BL >= 0) pinMode(TFT_BL, OUTPUT);
  setBacklight(0);                         // keep the screen dark until there is a picture
  delay(1500);                             // give the Serial Monitor time to connect

  Serial.println("\n=== Cat Buddy ===");
  Serial.printf("Reset reason: %s\n", resetReasonText());
  Serial.printf("Free heap: %u bytes, largest block: %u bytes (full screen buffer needs 115200)\n",
                ESP.getFreeHeap(), ESP.getMaxAllocHeap());

  Serial.printf("Display SPI clock: %ld Hz\n", (long)SPI_HZ);
  if (!panel->begin(SPI_HZ)) Serial.println("Display bus init FAILED - check the wiring");
  // Try the full 240-row screen buffer first, then a few rows shorter if RAM is tight.
  const int tryH[] = {240, 236, 232, 230, 224, 216};   // 230 fits the DevKit V1's ~110.5 KB block
  for (int h : tryH) {
    Arduino_Canvas *c = new Arduino_Canvas(240, h, panel, 0, (240 - h) / 2);
    if (c->begin(GFX_SKIP_OUTPUT_BEGIN)) {
      cv = c; CANVAS_H = h; CANVAS_Y = (240 - h) / 2; CY0 = 120 - CANVAS_Y; CYf = CY0;
      break;
    }
    delete c;
  }
  if (!cv) {
    while (true) {
      Serial.printf("Display init FAILED - not enough RAM for the screen buffer (largest block %u)\n", ESP.getMaxAllocHeap());
      delay(2000);
    }
  }
  Serial.printf("Screen buffer: 240 x %d\n", CANVAS_H);
  prefs.begin("catbuddy", false);
  applyTheme(prefs.getUChar("theme", 0));
  loadWifiSettings();
  panel->fillRect(0, 0, 240, CANVAS_Y, C_FACE);                              // rows the canvas never covers
  panel->fillRect(0, CANVAS_Y + CANVAS_H, 240, 240 - CANVAS_Y - CANVAS_H, C_FACE);
  Serial.println("Display OK");
  randomSeed(esp_random());

  autoMode    = prefs.getBool("auto", true);
  analogClock = prefs.getBool("analog", true);
  tmrSel      = prefs.getUChar("tsel", 1) % 4;
  setExpr(prefs.getUChar("expr", 0), false);

  Serial.println("Expressions:");
  for (int i = 0; i < NUM_EXPR; i++) Serial.printf("  %d = %s\n", i, EXPR[i].name);
  Serial.println("WiFi starts in 3 seconds...");
}

void loop() {
  unsigned long now = millis();
  wifiTick(now);                                      // WiFi on/off for time + weather
  Ev ev = readButton(now);
  handleSerial();

  switch (mode) {
    case M_FACES:
      if (ev == EV_SHORT) setExpr(cur + 1, true);
      else if (ev == EV_LONG) setMode(M_TIMER_SET);
      else if (ev == EV_VLONG) {
        autoMode = !autoMode; ringUntil = now + 1000;
        prefs.putBool("auto", autoMode);
        Serial.printf("Auto mode %s\n", autoMode ? "ON" : "OFF");
      }
      break;
    case M_TIMER_SET:
      if (ev == EV_SHORT) { tmrSel = (tmrSel + 1) % 4; lastSetPress = now; prefs.putUChar("tsel", tmrSel); }
      else if (ev == EV_LONG) setMode(M_STOPWATCH);
      else if (!btnDown && now - lastSetPress > TIMER_START_DELAY) startCatTimer();
      break;
    case M_TIMER_RUN:
      if (ev == EV_SHORT) {
        if (tmrPaused) { tmrEnd = now + tmrLeftAtPause; tmrPaused = false; }
        else { tmrLeftAtPause = tmrLeft(now); tmrPaused = true; }
      }
      else if (ev == EV_LONG) setMode(M_FACES);
      else if (tmrLeft(now) == 0) setMode(M_TIMER_DONE);
      break;
    case M_TIMER_DONE:
      if (ev == EV_SHORT || ev == EV_LONG || now - modeAt > 60000) setMode(M_FACES);
      break;
    case M_STOPWATCH:
      if (ev == EV_SHORT) {
        if (swRunning) { swAccum += now - swStart; swRunning = false; }
        else { swStart = now; swRunning = true; }
      }
      else if (ev == EV_VLONG && !swRunning) swAccum = 0;          // hold 3 s while stopped = reset
      else if (ev == EV_LONG) setMode(M_CLOCK);
      break;
    case M_CLOCK:
      if (ev == EV_SHORT) { analogClock = !analogClock; prefs.putBool("analog", analogClock); }
      else if (ev == EV_LONG) setMode(M_COLOUR);
      else if (ev == EV_VLONG) {                                   // hold 3 s = WiFi setup on/off
        if (portalOn) { stopPortal(now, "closed with the button"); nextWifiAt = now; }
        else startPortal(now, false);
      }
      break;
    case M_COLOUR:
      if (ev == EV_SHORT) {
        applyTheme(theme + 1); prefs.putUChar("theme", theme); switchedAt = now;
        panel->fillRect(0, 0, 240, CANVAS_Y, C_FACE);
        panel->fillRect(0, CANVAS_Y + CANVAS_H, 240, 240 - CANVAS_Y - CANVAS_H, C_FACE);
      }
      else if (ev == EV_LONG) setMode(M_FACES);
      break;
  }

  // after a successful WiFi setup: show the working clock for 8 s, then the faces
  if (backToFaces && !portalOn && timeSynced) {
    if (!syncSeenAt) syncSeenAt = now;
    else if (now - syncSeenAt > 8000) { backToFaces = false; if (mode == M_CLOCK) setMode(M_FACES); }
  }

  bool faceMode = (mode == M_FACES || mode == M_TIMER_DONE);
  if (mode == M_FACES && autoMode && now - switchedAt > AUTO_INTERVAL_MS)
    setExpr(pickAutoFace(), false);

  updateLife(now);
  cv->fillScreen(C_FACE);

  if (faceMode) {
    // features pop in with a springy bounce on change, then gentle breathing
    float ts = (now - switchedAt) / 1000.0f;
    S   = 1.0f - expf(-8 * ts) * cosf(14 * ts);
    CXf = 120;
    CYf = CY0 + sinf(now / 500.0f) * 2;
    if (S > 0.05f) EXPR[cur].draw(now / 1000.0f);
    if (mode == M_TIMER_DONE) drawTimerDone(now);
  } else if (mode == M_TIMER_SET) drawTimerSet(now);
  else if (mode == M_TIMER_RUN)   drawTimerRun(now);
  else if (mode == M_STOPWATCH)   drawStopwatch(now);
  else if (mode == M_COLOUR)      drawColour(now);
  else                            drawClock(now);

  if (now < ringUntil) ring(0, 360, 119, 112, autoMode ? C_GREEN : C_GREY);
  drawHoldFeedback();
  cv->flush();

  // cap the frame rate: the CPU rests between frames, which saves battery
  static unsigned long frameAt = 0;
  unsigned long spent = millis() - frameAt;
  if (spent < FRAME_MS) delay(FRAME_MS - spent);
  frameAt = millis();
}
