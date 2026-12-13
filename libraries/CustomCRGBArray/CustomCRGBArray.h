#ifndef CUSTOMCRGBARRAY_H
#define CUSTOMCRGBARRAY_H

#include <FastLED.h>

// A CRGBArray for the 32x32 panel whose [] operator takes the logical index x + y * 32.
// Only [] is remapped; FastLED functions that take the whole array (fill_solid, fadeToBlackBy,
// etc.) still see the LEDs in wiring order.
template<int SIZE>
class CustomCRGBArray : public CRGBArray<SIZE> {
public:
    static_assert(SIZE == 1024, "the pixel mapping is specific to the 32x32 panel");

    /// access a single element in this set, just like an array operator
    CRGB & operator[](int n) const {
        return CRGBArray<SIZE>::operator[](physicalIndex(n));
    }

    // The panel is wired as two 16-column serpentines, starting at the bottom-left corner. LEDs
    // 0-511 snake through the left half from row 31 up to row 0; LEDs 512-1023 snake back down
    // through the right half. In both halves, even rows run right to left.
    static uint16_t physicalIndex(uint16_t n) {
        uint8_t x = n % 32;
        uint8_t y = n / 32;
        uint8_t alongRow = (y % 2 == 0) ? 15 - x % 16 : x % 16;
        if (x < 16) {
            return (31 - y) * 16 + alongRow;
        }
        return 512 + y * 16 + alongRow;
    }
};

#endif
