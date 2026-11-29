// holocube u8g2 template - v1.0 main PCB, 7 panels (SH1107, 128x128, 4-wire HW SPI)
//   SI -> GPIO23, SCL -> GPIO18, A0/DC -> GPIO21, RES -> GPIO19 (all shared)
//   CS1..CS7 -> GPIO 13, 27, 26, 25, 33, 32, 16   (CS8 -> GPIO17, unused)
//
// Format: include/define libraries and constants; declare and initialize u8g2 objects; begin serial; hold cs high; begin SPI; (for every panel) set clock, u8g2 begin, dc-dc off, set contrast; draw by doing clearBuffer(), drawing methods, sendBuffer(); define any methods.


// ---------------- Libraries ----------------

#include <U8g2lib.h>
#include <SPI.h>


// ---------------- Constants ----------------

// Configuration
#define SPI_HZ    1000000   // Clock speed; 1 MHz = proven speed
#define CONTRAST  0xA2      // Panel contrast; 0x00..0xFF

// Pinouts
#define PIN_SCK   18
#define PIN_MOSI  23
#define PIN_DC    21
#define PIN_RST   19
#define PIN_CS8   17  // not used here
#define NUM_PANELS 7  // eighth panel not used

// Chip select pins
const uint8_t CS_PINS[NUM_PANELS] = {13, 27, 26, 25, 33, 32, 16};

// Hardware Constants
const float PX_LENGTH = 128;
const float MM_LENGTH = 20.14;   // length of the active area
const float LAYER_PITCH_MM = 2.5; // distance between neighbouring panels (centre to centre)


// ---------------- U8G2 Objects ----------------

// Declare and init u8g2 objects.
typedef U8G2_SH1107_PIMORONI_128X128_F_4W_HW_SPI Panel;  // proven working constructor
Panel panels[NUM_PANELS] = {
  Panel(U8G2_R0, CS_PINS[0], PIN_DC, U8X8_PIN_NONE),
  Panel(U8G2_R0, CS_PINS[1], PIN_DC, U8X8_PIN_NONE),
  Panel(U8G2_R0, CS_PINS[2], PIN_DC, U8X8_PIN_NONE),
  Panel(U8G2_R0, CS_PINS[3], PIN_DC, U8X8_PIN_NONE),
  Panel(U8G2_R0, CS_PINS[4], PIN_DC, U8X8_PIN_NONE),
  Panel(U8G2_R0, CS_PINS[5], PIN_DC, U8X8_PIN_NONE),
  Panel(U8G2_R0, CS_PINS[6], PIN_DC, U8X8_PIN_NONE),
};


// ---------------- Setup ----------------

void setup() {
  // Serial setup and boot delay.
  Serial.begin(115200); // ESP32 clock speed (Arduino = 9600 baud)

  Serial.println("Pre-delay boot");
  delay(100);
  Serial.println("Post-delay boot");

  // Set pin modes; CS idles HIGH to avoid activating all panels.
  pinMode_all();

  // Explicit pins keep MISO off GPIO19 (= RES).
  SPI.begin(PIN_SCK, -1, PIN_MOSI, -1);

  // One manual reset pulse for all panels.
  reset_all();

  // Initialize all panels (except #8).
  for (uint8_t i = 0; i < NUM_PANELS; i++) {
    panels[i].setBusClock(SPI_HZ);        // before begin()
    panels[i].begin();                    // init, clear RAM, display on
    panels[i].sendF("ca", 0xAD, 0x8A);    // internal DC-DC off (VPP is external)
    panels[i].setContrast(CONTRAST);
  }

  // Draw functions to run at setup.
  setup_draw();

  // Serial message confirmation.
  Serial.println("Panels initialized");
}


// ---------------- Loop ----------------

void loop() {
  // for each panel: clearBuffer(), draw, sendBuffer()
}


// ---------------- Draw Methods ----------------

// Functions guide: https://github.com/olikraus/u8g2/wiki/u8g2reference#drawframe

void setup_draw() {
  for (uint8_t i = 0; i < NUM_PANELS; i++) {
    Panel &p = panels[i];

    p.clearBuffer();

    axes(p, i);

    p.sendBuffer();
  }
}

void axes(Panel &p, uint8_t pn) {
  int axis_l = 100; // length of axes
  int axis_hl = axis_l/2;

  int l = 3; // length of tick mark
  int lo = l - 1; // how much to offset tick start/end from midpoint (64)

  int pitch = 20; // between tick marks
  int n = axis_hl / pitch; // number of ticks on each side

  double rw_px_pitch = MM_LENGTH / PX_LENGTH; // real life pitch between pixels on the display
  double rw_tick_pitch = (double)pitch * rw_px_pitch; // real life pitch between ticks

  bool endcaps = true; // notches at the end of the axes

  p.setFont(u8g2_font_4x6_tn);  // numeric-only font: digits, space, + , - . / :

  if (pn == 3) { // middle panel
    // x-axis
    p.drawLine(64-axis_hl, 64, 64+axis_hl, 64); // axis
    if (endcaps) {
      p.drawLine(64-axis_hl, 63, 64-axis_hl, 65); // left endcap
      p.drawLine(64+axis_hl, 63, 64+axis_hl, 65); // right endcap
    }
    for (int i = -n; i <= n; i++) {
      if (i == 0) continue; // prevent overlapping

      // Draw tick mark
      p.drawLine(64 + pitch * i, 64 - lo, 64 + pitch * i, 64 + lo); // pitches of 20px away from the y-axis, up to 3 in each direction

      // Draw number label, centered above the tick
      draw_label(p, 64 + pitch * i, 64 - lo - 2, i, true);
    }

    // y-axis
    p.drawLine(64, 64-axis_hl, 64, 64+axis_hl); // axis
    if (endcaps) {
      p.drawLine(63, 64-axis_hl, 65, 64-axis_hl); // left endcap
      p.drawLine(63, 64+axis_hl, 65, 64+axis_hl); // right endcap
    }
    for (int i = -n; i <= n; i++) {
      if (i == 0) continue; // prevent overlapping

      // Draw tick mark
      p.drawLine(64 - lo, 64 + pitch * i, 64 + lo, 64 + pitch * i); // pitches of 20px away from the x-axis, up to 3 in each direction

      // Draw number label, right of the tick, vertically centered on it
      draw_label(p, 64 + lo + 2, 64 + pitch * i + p.getAscent() / 2, -i, false);
    }

    // // z-axis (just the 0 label, optional)
    // draw_label(p, 64 + lo + 2, 64 + p.getAscent() / 2 - 2 * lo, 0, false);
  } else {
    // z-axis
    // Draw tick mark
    p.drawLine(64, 64 - lo, 64, 64 + lo); // vertical tickmarks at every panel except the middle one

    // Draw number label in x/y tick units: panel distance from the middle / real length of one x/y tick
    draw_label(p, 64 + lo + 2, 64 + p.getAscent() / 2 - 2 * lo, (pn - 3) * LAYER_PITCH_MM / rw_tick_pitch, false);
  }
}

// Draws a number label (e.g. "-3", "0.5", "-1.25") with its baseline at y.
// Rounds to at most 2 decimal places (0.79, -2.38) and drops trailing zeros, so whole numbers print without a decimal point.
// centered = true: x is the horizontal center of the text; false: x is its left edge.
void draw_label(Panel &p, int x, int y, float value, bool centered) {
  char buf[12];
  snprintf(buf, sizeof(buf), "%.2f", value);  // "-" is ASCII 0x2D, "." is 0x2E

  // Strip trailing zeros, then a trailing '.' ("3.00" -> "3", "1.50" -> "1.5")
  char *end = buf + strlen(buf) - 1;
  while (*end == '0') *end-- = '\0';
  if (*end == '.') *end = '\0';
  if (strcmp(buf, "-0") == 0) strcpy(buf, "0");  // e.g. -0.001 rounds to "-0.00"

  if (centered) x -= p.getStrWidth(buf) / 2;
  p.drawStr(x, y, buf);
}

// ---------------- Helper Methods ----------------

// Declares the pinMode for all pins.
void pinMode_all() {
  for (uint8_t i = 0; i < NUM_PANELS; i++) { digitalWrite(CS_PINS[i], HIGH); pinMode(CS_PINS[i], OUTPUT); } // CS and RES idle HIGH: write the level first so the pin never glitches LOW when it becomes an output.
  digitalWrite(PIN_CS8, HIGH); pinMode(PIN_CS8, OUTPUT);
  digitalWrite(PIN_RST, HIGH); pinMode(PIN_RST, OUTPUT);
  pinMode(PIN_DC, OUTPUT);
}

// Chip select LOW (activated) for all panels.
void select_all() {
  for (uint8_t i = 0; i < NUM_PANELS; i++) { pinMode(CS_PINS[i], OUTPUT); digitalWrite(CS_PINS[i], LOW); }
  pinMode(PIN_CS8, OUTPUT); digitalWrite(PIN_CS8, LOW);
}

// Chip select HIGH (deactivated) for all panels.
void deselect_all() {
  for (uint8_t i = 0; i < NUM_PANELS; i++) { pinMode(CS_PINS[i], OUTPUT); digitalWrite(CS_PINS[i], HIGH); }
  pinMode(PIN_CS8, OUTPUT); digitalWrite(PIN_CS8, HIGH);
}

// Pulses reset pin which is attached to all pins through hardware.
void reset_all() {
  digitalWrite(PIN_RST, LOW);  delay(100);
  digitalWrite(PIN_RST, HIGH); delay(100);
}