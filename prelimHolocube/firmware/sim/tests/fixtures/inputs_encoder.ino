// Rotary encoder (KY-040 on CLK 35 / DT 34 / SW 22) as the simulator models it. Prints key=value lines for the test.
#include <SPI.h>
#include <FunctionalInterrupt.h>

const int CLK = 35, DT = 34, SW = 22;
volatile int cw = 0, ccw = 0;           // classic decoder: on CLK falling, DT high = clockwise
volatile int quarter = 0, bad = 0;      // state-table decoder on every CLK/DT edge
volatile uint8_t lastAB = 3;
volatile int pushes = 0;

void IRAM_ATTR onClkFall() { if (digitalRead(DT)) cw = cw + 1; else ccw = ccw + 1; }
void IRAM_ATTR onEdge() {
  static const int8_t STEP[16] = {0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0};
  uint8_t ab = (digitalRead(CLK) << 1) | digitalRead(DT);
  uint8_t i = (lastAB << 2) | ab;
  if (ab != lastAB && STEP[i] == 0) bad = bad + 1;    // both lines changed between two handler runs: an edge was lost
  quarter = quarter + STEP[i];
  lastAB = ab;
}

class Clicker {                          // a member function as a handler, through std::function
 public:
  void begin(int pin) { attachInterrupt(pin, std::bind(&Clicker::hit, this), FALLING); }
  void hit() { pushes = pushes + 1; }
};
Clicker clicker;
uint8_t junk[4000];

void setup() {
  Serial.begin(115200);
  pinMode(CLK, INPUT);
  pinMode(DT, INPUT);
  pinMode(SW, INPUT_PULLUP);
  pinMode(36, INPUT_PULLUP);             // no pull-ups on GPIO34-39: floats, and the lint says so
  Serial.printf("idle=%d,%d,%d float36=%d\n", digitalRead(CLK), digitalRead(DT), digitalRead(SW), digitalRead(36));
  attachInterrupt(CLK, onClkFall, FALLING);   // replaced below: one handler per pin, as on the ESP32
  attachInterruptArg(CLK, [](void *) { onEdge(); if (!digitalRead(CLK)) onClkFall(); }, nullptr, CHANGE);
  attachInterrupt(DT, onEdge, CHANGE);
  clicker.begin(SW);
  SPI.begin(18, -1, 23, -1);
}

void loop() {
  static uint32_t lastReport = 0;
  // one long host call (32 ms of SPI at 1 MHz): edges arriving meanwhile must still reach the handlers one by one
  SPI.beginTransaction(SPISettings(1000000, MSBFIRST, SPI_MODE0));
  SPI.writeBytes(junk, sizeof junk);
  SPI.endTransaction();
  if (millis() - lastReport >= 1000) {
    lastReport = millis();
    noInterrupts();
    int a = cw, b = ccw, q = quarter, e = bad, p = pushes;
    interrupts();
    Serial.printf("t%lu cw=%d ccw=%d q=%d bad=%d push=%d\n", (unsigned long)(millis() / 1000), a, b, q, e, p);
  }
  delay(1);
}
