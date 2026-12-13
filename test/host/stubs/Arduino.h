// Host-side stand-in for the parts of the Arduino core that sketches use. Extend as needed.
#pragma once
#include <cstdint>
#include <cstdlib>
#include <cstring>

// Tests can set these to control what the sketch sees.
inline uint32_t fakeMillis = 0;
inline int fakeAnalogReading = 517;

inline uint32_t millis() { return fakeMillis; }

#define A0 0
inline int analogRead(int) { return fakeAnalogReading; }

// Same behavior as the AVR core: randomSeed(0) is ignored, random(n) is random() % n.
inline void randomSeed(unsigned long seed) { if (seed != 0) srandom(seed); }
inline long random(long howbig) { return howbig == 0 ? 0 : ::random() % howbig; }
inline long random(long howsmall, long howbig) { return howsmall >= howbig ? howsmall : random(howbig - howsmall) + howsmall; }

// On the host there's no separate flash memory, so PROGMEM data is read like any other.
#define PROGMEM
#define pgm_read_byte(address) (*(const uint8_t *)(address))
#define pgm_read_word(address) (*(const uint16_t *)(address))
