// holocube u8g2 template - v1.0 main PCB, 7 panels (SH1107, 128x128, 4-wire HW SPI)
//   SI -> GPIO23, SCL -> GPIO18, A0/DC -> GPIO21, RES -> GPIO19 (all shared)
//   CS1..CS7 -> GPIO 13, 27, 26, 25, 33, 32, 16   (CS8 -> GPIO17, unused)
//
// Format: include/define libraries and constants; declare and initialize u8g2 objects; begin serial; hold cs high; begin SPI; (for every panel) set clock, u8g2 begin, dc-dc off, set contrast; draw by doing clearBuffer(), drawing methods, sendBuffer(); define any methods.


// ---------------- Libraries ----------------

#include <U8g2lib.h>
#include <SPI.h>
#include <string.h>
#include <vector> // only on ESP32
#include "Equation.h"
#include "Vec3.h"


// ---------------- Constants and Variables ----------------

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

// Global Vars
const float PX_LENGTH = 128; // length of the active area in px
const float MM_LENGTH = 20.14; // length of the active area in mm

const float LAYER_PITCH_MM = 2.5; // distance between neighbouring panels (centre to centre)

const int TICK_PITCH = 20; // pixels between tick marks
const float RW_PX_PITCH = MM_LENGTH / PX_LENGTH; // real life pitch between pixels on the display
const float RW_TICK_PITCH = (float)TICK_PITCH * RW_PX_PITCH; // real life pitch between ticks

float window_x, window_y, window_z, window_hx, window_hy, window_hz; // XYZ window size (hl is 1/2 length)

const int AXIS_L = 100; // length of xy axes in pixels (hl is 1/2 length)
const int AXIS_HL = AXIS_L / 2;
const int AXIS_ZL = 7; // fixed; length of z axis in pixels (hl is 1/2 length)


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


// ---------------- Classes and Structs ----------------

// 3D graph struct including set of active points
struct Graph {
  // Note: Vec3 (3D vector struct + arithmetic) is in Vec3.h
  // Note: valid math symbols: x, y, z, 0-9, +, -, *, /, ^, (, ), =, ., e, pi, sin, cos, tan, log_10, ln; extension: trig cofunctions, all inverse trig
  // Note: points[i][j][k] is now bit-packed into active_bits[] to save RAM and dynamically computed from the pitch
  static const int N_POINTS = AXIS_L * AXIS_L * AXIS_ZL; // number of possible points
  uint8_t active_bits[(N_POINTS + 7) / 8]; // 1 bit per point; 'on' points are on the graph of the equation (~8.75 KB)
  float pitch_x, pitch_y, pitch_z; // axis units per pixel (set in constructor)
  float tolerance; // max distance (in voxels) from a display point to the surface for the point to be lit

  // Constructor: automatically decides which voxels are lit / are on the graph; must be called after axes() to use window variables
  Graph(const Equation &eq) {
    pitch_x = window_x / AXIS_L; // x-axis units per pixel
    pitch_y = window_y / AXIS_L; // y-axis units per pixel
    pitch_z = window_z / (AXIS_ZL / 2); // z-axis units per panel; matches axes() labels: panel k sits at (k - 3) * window_z / 3
    tolerance = 0.5f; // half a voxel: a point is lit if the surface passes within half a voxel of it

    // Decide which points are on the graph
    for (int i = 0; i < AXIS_L; i++) { // X val
      yield(); // let other tasks / the watchdog run; this loop does ~70,000 Newton solves
      for (int j = 0; j < AXIS_L; j++) { // Y val
        for (int k = 0; k < AXIS_ZL; k++) { // Z val
          set_active(i, j, k, dist_to_surface(eq, point(i, j, k)) <= tolerance);
        }
      }
    }
  }

  // Push the points on the graph to the buffer (for entire stack)
  void plot(Panel &p, int i) {
    for (int x = 0; x < AXIS_L; x++) {
      for (int y = 0; y < AXIS_L; y++) {
        if (is_active(x, y, i)) {
          p.drawPixel(64 - AXIS_HL + x, 64 - AXIS_HL + y); // adjust for axes not filling the complete screen
        }
      }
    }
  }

  // Coordinates of display point (i, j, k), starting from top-left-back corner; computed instead of stored to save RAM
  Vec3 point(int i, int j, int k) const {
    return {pitch_x * i - window_hx, pitch_y * j - window_hy, pitch_z * (k - AXIS_ZL / 2)}; // linear function; middle panel (k = 3) is z = 0
  }

  // Bit-packed access to the on/off value of point (i, j, k)
  static int bit_index(int i, int j, int k) { return (i * AXIS_L + j) * AXIS_ZL + k; }

  bool is_active(int i, int j, int k) const {
    int b = bit_index(i, j, k);
    return active_bits[b >> 3] & (1 << (b & 7));
  }

  void set_active(int i, int j, int k, bool on) {
    int b = bit_index(i, j, k);
    if (on) active_bits[b >> 3] |=  (1 << (b & 7));
    else    active_bits[b >> 3] &= ~(1 << (b & 7));
  }

  // Approximate distance from point x to the surface f(x, y, z) = 0, measured in voxels
  // (each axis is divided by its pitch, so 1.0 = one display point along any axis).
  // Uses Newton's method along the gradient to find a nearby point q on the surface, then returns |q - x|.
  // Returns INFINITY if Newton's method doesn't converge, or wanders more than give_up voxels away
  // (the surface isn't near x, so x can't be lit; stopping early skips most of the work for most voxels).
  float dist_to_surface(const Equation &f, Vec3 x) const {
    const float tol = 1e-3f; // tolerance for distance to root
    const float h = 1e-3f; // step for forward-difference derivatives (larger than 1e-6 to avoid float rounding noise)
    const float eps = 1e-12f; // very small value to avoid div by 0
    const int max_iter = 50; // give up if Newton's method doesn't converge
    const float give_up = tolerance + 3.5f; // 4 voxels; anything farther can't be lit, so stop early (2 lost ~1% of voxels on steep surfaces like z = 2sin(3xy))

    Vec3 q = x;
    float fq = f.input(q); // f(q), computed once per step and reused

    for (int it = 0; it < max_iter && fabsf(fq) > tol; it++) {
      Vec3 grad = { // forward differences: 3 extra evaluations instead of 6
        (f.input(q.x + h, q.y, q.z) - fq) / h,
        (f.input(q.x, q.y + h, q.z) - fq) / h,
        (f.input(q.x, q.y, q.z + h) - fq) / h,
      };
      q -= (fq / (sq_norm(grad) + eps)) * grad;
      if (voxel_dist(q, x) > give_up) return INFINITY; // surface isn't near this voxel
      fq = f.input(q);
    }

    if (!(fabsf(fq) <= tol)) return INFINITY; // didn't converge (also catches NaN)
    return voxel_dist(q, x);
  }

  // Distance between two points in voxels (each axis divided by its pitch)
  float voxel_dist(Vec3 q, Vec3 x) const {
    Vec3 d = {(q.x - x.x) / pitch_x, (q.y - x.y) / pitch_y, (q.z - x.z) / pitch_z};
    return sqrtf(sq_norm(d));
  }

  // Helper function: 3D squared norm
  static float sq_norm(Vec3 p) {
    return p.x*p.x + p.y*p.y + p.z*p.z;
  }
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
  std::vector<Symbol> tokens = {Z, EQUAL, X, PWROF, TWO, PLUS, Y, PWROF, TWO};
  const Equation eq(tokens);

  set_window(); // must run before Graph is built: the constructor reads window_*
  static Graph g(eq); // static: off the stack, built once

  for (uint8_t i = 0; i < NUM_PANELS; i++) {
    Panel &p = panels[i];
    p.clearBuffer();

    axes(p, i); // draws axes
    g.plot(p, i); // draws points to buffer
    
    p.sendBuffer();
  }
}

void loop_draw() {

}

// ---------------- Main Methods ----------------

// Sets the XYZ window size (window_*) from the tick spacing; call before building a Graph.
void set_window() {
  window_x = window_y = (float)AXIS_L / TICK_PITCH;
  window_z = 3 * LAYER_PITCH_MM / RW_TICK_PITCH; // slightly shorter than xy axes
  window_hx = window_x / 2;
  window_hy = window_y / 2;
  window_hz = window_z / 2;
}

void axes(Panel &p, uint8_t pn) {
  int l = 3; // length of tick mark
  int lo = l - 1; // how much to offset tick start/end from midpoint (64)
  
  int n = AXIS_HL / TICK_PITCH; // number of ticks on each side

  bool endcaps = true; // notches at the end of the axes

  if (pn == 3) { // middle panel
    // x-axis
    p.drawLine(64-AXIS_HL, 64, 64+AXIS_HL, 64); // axis
    if (endcaps) {
      p.drawLine(64-AXIS_HL, 63, 64-AXIS_HL, 65); // left endcap
      p.drawLine(64+AXIS_HL, 63, 64+AXIS_HL, 65); // right endcap
    }
    for (int i = -n; i <= n; i++) {
      if (i == 0) continue; // prevent overlapping

      // Draw tick mark
      p.drawLine(64 + TICK_PITCH * i, 64 - lo, 64 + TICK_PITCH * i, 64 + lo); // pitches of 20px away from the y-axis, up to 3 in each direction

      // Draw number label, centered above the tick
      draw_label(p, 64 + TICK_PITCH * i, 64 - lo - 2, i, true);
    }

    // y-axis
    p.drawLine(64, 64-AXIS_HL, 64, 64+AXIS_HL); // axis
    if (endcaps) {
      p.drawLine(63, 64-AXIS_HL, 65, 64-AXIS_HL); // left endcap
      p.drawLine(63, 64+AXIS_HL, 65, 64+AXIS_HL); // right endcap
    }
    for (int i = -n; i <= n; i++) {
      if (i == 0) continue; // prevent overlapping

      // Draw tick mark
      p.drawLine(64 - lo, 64 + TICK_PITCH * i, 64 + lo, 64 + TICK_PITCH * i); // pitches of 20px away from the x-axis, up to 3 in each direction

      // Draw number label, right of the tick, vertically centered on it
      draw_label(p, 64 + lo + 2, 64 + TICK_PITCH * i + p.getAscent() / 2, -i, false);
    }

    // // z-axis (just the 0 label, optional)
    // draw_label(p, 64 + lo + 2, 64 + p.getAscent() / 2 - 2 * lo, 0, false);

    // Axis Labels
    p.setFont(u8g2_font_5x7_tr);
    p.drawStr(5, 67, "X");  // X label (y is the baseline)
    p.drawStr(62, 10, "Y");  // Y label
    
  } else {
    // z-axis
    // Draw tick mark
    p.drawLine(64, 64 - lo, 64, 64 + lo); // vertical tickmarks at every panel except the middle one

    // Draw number label in x/y tick units: panel distance from the middle / real length of one x/y tick
    draw_label(p, 64 + lo + 2, 64 + p.getAscent() / 2 - 2 * lo, (pn - 3) * LAYER_PITCH_MM / RW_TICK_PITCH, false);

    // Z Axis Label
    if (pn == NUM_PANELS - 1) {
      p.setFont(u8g2_font_5x7_tr);
      p.drawStr(68, 72, "Z"); // Z label
    }
  }
}

// Draws a number label (e.g. "-3", "0.5", "-1.25") with its baseline at y.
// Rounds to at most 2 decimal places (0.79, -2.38) and drops trailing zeros, so whole numbers print without a decimal point.
// centered = true: x is the horizontal center of the text; false: x is its left edge.
void draw_label(Panel &p, int x, int y, float value, bool centered) {
  p.setFont(u8g2_font_4x6_tn);  // numeric-only font: digits, space, + , - . / :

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

// Array length() helper function
template <typename T, size_t N>
size_t length(const T (&)[N]) {
  return N;
}