// Host-side stand-in for the parts of FastLED that sketches use. Extend as needed.
#pragma once
#include <cstdint>
#include "Arduino.h"

struct CRGB {
    uint8_t r = 0, g = 0, b = 0;

    enum HTMLColorCode { Black = 0x000000 };

    CRGB() {}
    CRGB(uint8_t r, uint8_t g, uint8_t b) : r(r), g(g), b(b) {}
    CRGB(HTMLColorCode code) : r(code >> 16), g(code >> 8), b(code) {}

    bool operator==(const CRGB &other) const { return r == other.r && g == other.g && b == other.b; }
    bool operator!=(const CRGB &other) const { return !(*this == other); }
};

template<int SIZE>
struct CRGBArray {
    mutable CRGB entries[SIZE];  // in physical (wiring) order, as FastLED would send them

    CRGB &operator[](int n) const { return entries[n]; }
    operator CRGB *() { return entries; }
};

struct CRGBPalette16 {};
inline const CRGBPalette16 RainbowColors_p;

// Encodes the palette index instead of a real color, so tests can check which index was asked for.
inline CRGB ColorFromPalette(const CRGBPalette16 &, uint8_t index, uint8_t brightness = 255)
{
    return CRGB(index, 1, brightness);
}

#define NEOPIXEL 0

struct FakeFastLED {
    int showCount = 0;
    uint8_t brightness = 255;

    template<int CHIPSET, int DATA_PIN>
    void addLeds(CRGB *, int) {}
    void setBrightness(uint8_t b) { brightness = b; }
    void clear(bool = false) {}
    void show() { showCount++; }
};
inline FakeFastLED FastLED;
