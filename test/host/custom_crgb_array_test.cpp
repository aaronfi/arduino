#include "test_helpers.h"
#include "CustomCRGBArray.h"
#include "fixtures/panel_wiring.h"

int main()
{
    // The mapping formula reproduces the original lookup table exactly.
    for (int n = 0; n < 1024; n++) {
        CHECK(CustomCRGBArray<1024>::physicalIndex(n) == expectedPhysicalIndex[n],
              "pixel %d: got %d, expected %d", n, CustomCRGBArray<1024>::physicalIndex(n), expectedPhysicalIndex[n]);
    }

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
    CHECK(leds.entries[expectedPhysicalIndex[5 + 7 * 32]] == CRGB(1, 2, 3), "write through [] went to the wrong LED");

    return finishTests();
}
