#include "test_helpers.h"
#include "CustomCRGBArray.h"
#include "fixtures/panel_wiring.h"

int main()
{
    // The mapping formula reproduces the original lookup table turned 180 degrees, which takes
    // pixel (x, y) to (31 - x, 31 - y), or index n to 1023 - n.
    for (int n = 0; n < 1024; n++) {
        CHECK(CustomCRGBArray<1024>::physicalIndex(n) == expectedPhysicalIndex[1023 - n],
              "pixel %d: got %d, expected %d", n, CustomCRGBArray<1024>::physicalIndex(n), expectedPhysicalIndex[1023 - n]);
    }

    // The bottom-left pixel is the first LED on the strip.
    CHECK(CustomCRGBArray<1024>::physicalIndex(0 + 31 * 32) == 0, "bottom-left pixel should be LED 0");

    // Every physical LED is reached by exactly one pixel.
    bool used[1024] = {};
    for (int n = 0; n < 1024; n++) {
        uint16_t p = CustomCRGBArray<1024>::physicalIndex(n);
        CHECK(p < 1024 && !used[p], "physical LED %d reached twice or out of range", p);
        if (p < 1024) used[p] = true;
    }

    // Writing through [] lands in the physical slot.
    CustomCRGBArray<1024> leds;
    leds[5 + 7 * 32] = CRGB(1, 2, 3);
    CHECK(leds.entries[expectedPhysicalIndex[1023 - (5 + 7 * 32)]] == CRGB(1, 2, 3), "write through [] went to the wrong LED");

    return finishTests();
}
