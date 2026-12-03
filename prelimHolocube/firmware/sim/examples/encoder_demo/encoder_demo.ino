// Rotary encoder demo for the Holocube v3 board: a KY-040 on CLK = GPIO35, DT = GPIO34, SW = GPIO22.
// Turning the knob moves a marker through the 7 layers of the stack and counts detents; pressing it resets the count.
// The indicator LED on GPIO4 flashes on every detent.
//
// In the simulator: use the encoder in the Inputs panel (the arrow buttons, or scroll the mouse wheel over the knob),
// or headless:  node tools/headless.js examples/encoder_demo/encoder_demo.ino --input encoder:3@1 --input encoder:-5@2
//
// Wiring notes (ESP32 DevKit V1):
//   * GPIO34 and GPIO35 are input-only and have NO internal pull resistors. The KY-040 module's own 10k pull-ups hold
//     CLK and DT high, so plain INPUT is right for them.
//   * The KY-040's pull-up for SW is often not fitted, so SW uses the ESP32's internal pull-up (GPIO22 has one).
//   * RES is on GPIO19, which is also the default SPI MISO: SPI.begin(SCK, -1, MOSI, -1) must come before the panels
//     start, or the SPI driver takes GPIO19 and the reset line never pulses.
#include <U8g2lib.h>
#include <SPI.h>

#define PIN_SCK   18
#define PIN_MOSI  23
#define PIN_DC    21
#define PIN_RST   19
#define ENC_CLK   35
#define ENC_DT    34
#define ENC_SW    22
#define PIN_LED   4
#define NUM_PANELS 7
const uint8_t CS_PINS[NUM_PANELS] = {13, 27, 26, 25, 33, 32, 16};

typedef U8G2_SH1107_PIMORONI_128X128_F_4W_HW_SPI Panel;
Panel panels[NUM_PANELS] = {
  Panel(U8G2_R0, CS_PINS[0], PIN_DC, PIN_RST),   // only the first one owns the (shared) reset line
  Panel(U8G2_R0, CS_PINS[1], PIN_DC, U8X8_PIN_NONE),
  Panel(U8G2_R0, CS_PINS[2], PIN_DC, U8X8_PIN_NONE),
  Panel(U8G2_R0, CS_PINS[3], PIN_DC, U8X8_PIN_NONE),
  Panel(U8G2_R0, CS_PINS[4], PIN_DC, U8X8_PIN_NONE),
  Panel(U8G2_R0, CS_PINS[5], PIN_DC, U8X8_PIN_NONE),
  Panel(U8G2_R0, CS_PINS[6], PIN_DC, U8X8_PIN_NONE),
};

// Quadrature decoder: every edge on CLK or DT looks up (previous AB, new AB) in a table. Valid steps count +-1,
// contact bounce just goes back and forth, impossible jumps count 0. A KY-040 detent is 4 steps.
volatile int32_t quarterSteps = 0;
volatile uint8_t lastAB = 3;
void IRAM_ATTR onEncoderEdge() {
  static const int8_t STEP[16] = {0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0};
  uint8_t ab = (digitalRead(ENC_CLK) << 1) | digitalRead(ENC_DT);
  quarterSteps += STEP[(lastAB << 2) | ab];
  lastAB = ab;
}

int32_t readDetents() {
  noInterrupts();
  int32_t q = quarterSteps;
  interrupts();
  return q >= 0 ? q / 4 : -((-q) / 4);
}

void draw(int32_t count) {
  int layer = ((count % NUM_PANELS) + NUM_PANELS) % NUM_PANELS;   // which layer the marker is on
  for (uint8_t i = 0; i < NUM_PANELS; i++) {
    Panel &u = panels[i];
    u.clearBuffer();
    u.drawCircle(64, 64, 40);                       // a ring on every layer: a tube through the stack
    if (i == layer) {
      u.drawDisc(64, 64, 30);
      u.setDrawColor(0);
      u.setFont(u8g2_font_logisoso24_tn);
      char buf[12];
      snprintf(buf, sizeof buf, "%ld", (long)count);
      u.drawStr(64 - u.getStrWidth(buf) / 2, 76, buf);
      u.setDrawColor(1);
    }
    if (i == 0) {
      u.setFont(u8g2_font_6x10_tr);
      u.drawStr(2, 10, "turn: move / count");
      u.drawStr(2, 124, "press: reset");
    }
    u.sendBuffer();
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(ENC_CLK, INPUT);          // pulled up on the KY-040 module
  pinMode(ENC_DT, INPUT);
  pinMode(ENC_SW, INPUT_PULLUP);    // switch to GND
  pinMode(PIN_LED, OUTPUT);
  lastAB = (digitalRead(ENC_CLK) << 1) | digitalRead(ENC_DT);
  attachInterrupt(digitalPinToInterrupt(ENC_CLK), onEncoderEdge, CHANGE);
  attachInterrupt(digitalPinToInterrupt(ENC_DT), onEncoderEdge, CHANGE);

  SPI.begin(PIN_SCK, -1, PIN_MOSI, -1);
  for (uint8_t i = 0; i < NUM_PANELS; i++) { pinMode(CS_PINS[i], OUTPUT); digitalWrite(CS_PINS[i], HIGH); }
  for (uint8_t i = 0; i < NUM_PANELS; i++) {
    Panel &u = panels[i];
    u.setBusClock(4000000UL);
    u.beginSimple();
    u.sendF("ca", 0xAD, 0x8A);        // DC-DC off: VPP is external
    u.setContrast(0xFF);
    u.clearBuffer();
    u.sendBuffer();
  }
  for (uint8_t i = 0; i < NUM_PANELS; i++) panels[i].setPowerSave(0);
  delay(100);
  draw(0);
  Serial.println("encoder demo: turn the knob, press to reset");
}

void loop() {
  static int32_t shown = 0;
  static bool swWas = false;
  static uint32_t swChangedMs = 0, ledOffMs = 0;

  int32_t count = readDetents();
  if (count != shown) {
    Serial.printf("count %ld (%s)\n", (long)count, count > shown ? "clockwise" : "anticlockwise");
    shown = count;
    digitalWrite(PIN_LED, HIGH);
    ledOffMs = millis() + 30;
    draw(count);
  }
  if (ledOffMs && (int32_t)(millis() - ledOffMs) >= 0) { digitalWrite(PIN_LED, LOW); ledOffMs = 0; }

  bool sw = digitalRead(ENC_SW) == LOW;
  if (sw != swWas && millis() - swChangedMs > 20) {   // 20 ms debounce
    swWas = sw;
    swChangedMs = millis();
    if (sw) {
      noInterrupts(); quarterSteps = 0; interrupts();
      shown = 0;
      Serial.println("reset");
      draw(0);
    }
  }
  delay(2);
}
