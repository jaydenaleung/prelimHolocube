// FunctionalInterrupt.h (arduino-esp32 core): attachInterrupt with a std::function, so a lambda that captures state
// or a bound member function can be an interrupt handler. Like on the ESP32, sketches include this header themselves.
#ifndef CORE_CORE_FUNCTIONALINTERRUPT_H_
#define CORE_CORE_FUNCTIONALINTERRUPT_H_

#include <functional>
#include <stdint.h>

struct InterruptArgStructure {
  std::function<void(void)> interruptFunction;
};

void(attachInterrupt)(uint8_t pin, std::function<void(void)> intRoutine, int mode);

#endif
