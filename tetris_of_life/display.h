// The 32x32 LED panel, shared by both games.
#pragma once

#include "config.h"           // defines NUM_LEDS; used here and also in our custom library, CustomCRGBArray
#include "FastLED.h"          // FastLED library to control the LEDs
#include "CustomCRGBArray.h"

const uint8_t WIDTH = 32;
const uint8_t HEIGHT = 32;
static_assert(WIDTH * HEIGHT == NUM_LEDS, "display size must match the LED panel");

CustomCRGBArray<NUM_LEDS> leds;

bool isLit(uint8_t x, uint8_t y)
{
    return leds[x + y * WIDTH] != CRGB(CRGB::Black);
}

// `amount` of the way from `from` to `to`, out of 255.
uint8_t mix8(uint8_t from, uint8_t to, uint8_t amount)
{
    return from + ((int16_t)to - from) * amount / 255;
}

CRGB mixColor(CRGB from, CRGB to, uint8_t amount)
{
    return CRGB(mix8(from.r, to.r, amount), mix8(from.g, to.g, amount), mix8(from.b, to.b, amount));
}
