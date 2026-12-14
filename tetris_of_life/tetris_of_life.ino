// Conway's Game of Life and Tetris, taking turns forever. When a Life run ends, its live cells fall
// into the Tetris well and become the floor of the next game. When that game ends, its final
// screen, walls and side panel included, becomes the next Life board.

#include "display.h"
#include "life.h"
#include "tetris.h"

#define DATA_PIN 2

// ---- Transitions ----

const uint8_t FALL_GRAVITY = 120;       // pixels per second per second, for cells falling into the well
const uint16_t FADE_IN_MS = 600;        // meanwhile, the Tetris walls and side panel fade in
const uint16_t SETTLE_MS = 300;         // then the fallen cells turn into Tetris blocks
const uint8_t MAX_PILE_ROWS = 6;        // the most rows of blocks the fallen cells can make
const uint16_t FADE_TO_LIFE_MS = 1000;  // when Tetris ends, its colors fade into Life's

enum Mode : uint8_t { LIFE, DROPPING, SETTLING, TETRIS, FADING_TO_LIFE };

Mode mode;
uint32_t modeStartMs;
uint8_t pileCells[tetris::COLS];   // live cells falling into each column of the well
uint8_t pileBlocks[tetris::COLS];  // the blocks they make, four cells to a block, rounding up
uint8_t fadeDone;                  // how far the fade to Life has gotten, out of 255

void setMode(Mode newMode)
{
    mode = newMode;
    modeStartMs = millis();
}

// `elapsed` out of `duration`, as a fraction of 255.
uint8_t progress(uint32_t elapsed, uint16_t duration)
{
    return elapsed >= duration ? 255 : elapsed * 255 / duration;
}

// ---- Life to Tetris: the live cells fall into the well ----
// Cells above the well (or its walls) stack up in the column beneath them, lowest first, two to a
// pixel row, so every four cells fill one block. Cells above the side panel fall off the display.

uint8_t leftPixel(uint8_t col)
{
    return tetris::FIELD_LEFT + col * tetris::CELL;
}

// The pixel columns whose cells fall into a column of the well. The walls feed the columns beside them.
uint8_t firstFeeder(uint8_t col)
{
    return col == 0 ? 0 : leftPixel(col);
}

uint8_t lastFeeder(uint8_t col)
{
    return col == tetris::COLS - 1 ? tetris::FIELD_RIGHT : leftPixel(col) + tetris::CELL - 1;
}

// Where the nth cell to land in a column comes to rest.
uint8_t pileX(uint8_t col, uint8_t n)
{
    return leftPixel(col) + n % 2;
}

uint8_t pileY(uint8_t n)
{
    return tetris::FIELD_BOTTOM - 1 - n / 2;
}

uint16_t fallDistance(uint32_t ms)
{
    if (ms > 2000) {
        ms = 2000;
    }
    return (uint32_t)FALL_GRAVITY * ms * ms / 2000000;
}

void startDropping()
{
    tetris::newGame();
    for (uint8_t col = 0; col < tetris::COLS; col++) {
        uint8_t cells = 0;
        for (uint8_t x = firstFeeder(col); x <= lastFeeder(col); x++) {
            for (uint8_t y = 0; y < HEIGHT; y++) {
                cells += life::isAlive(x, y);
            }
        }
        pileCells[col] = cells;
        pileBlocks[col] = (cells + 3) / 4 < MAX_PILE_ROWS ? (cells + 3) / 4 : MAX_PILE_ROWS;
    }
    setMode(DROPPING);
}

// Draws each live cell `drop` pixels below where it started, or where it comes to rest if that's
// sooner. Returns whether any are still falling.
bool drawFallingCells(uint16_t drop)
{
    bool falling = false;
    uint8_t offset = life::colorOffset();
    for (uint8_t x = tetris::FIELD_RIGHT + 1; x < WIDTH; x++) {
        for (uint8_t y = 0; y < HEIGHT; y++) {
            if (life::isAlive(x, y) && y + drop < HEIGHT) {
                leds[x + (y + drop) * WIDTH] = life::columnColor(x, offset);
                falling = true;
            }
        }
    }
    for (uint8_t col = 0; col < tetris::COLS; col++) {
        uint8_t landed = 0;  // so far, in the order the cells come to rest
        for (int8_t y = HEIGHT - 1; y >= 0; y--) {
            for (uint8_t x = firstFeeder(col); x <= lastFeeder(col); x++) {
                if (!life::isAlive(x, y)) {
                    continue;
                }
                uint8_t n = landed++;
                bool extra = n >= 4 * pileBlocks[col];  // past the pile's height limit
                int16_t restY = extra ? pileY(4 * pileBlocks[col]) : pileY(n);
                int16_t atY = y + drop;
                bool halfway = 2 * (atY - y) >= restY - y;  // where a cell shifts over to its spot in the pile
                if (atY < restY) {
                    falling = true;
                } else if (extra) {
                    continue;  // vanishes on landing
                } else {
                    atY = restY;  // cells already below their resting place (like on the floor) pop up into it
                }
                uint8_t atX = halfway ? pileX(col, n) : x;
                leds[atX + atY * WIDTH] = life::columnColor(atX, offset);
            }
        }
    }
    return falling;
}

// The piece whose color is closest to `color`.
uint8_t closestPieceType(CRGB color)
{
    uint8_t best = 0;
    uint32_t bestDistance = 0xFFFFFFFF;
    for (uint8_t type = 0; type < tetris::PIECE_TYPES; type++) {
        CRGB piece = tetris::PIECE_COLORS[type];
        int16_t dr = piece.r - color.r, dg = piece.g - color.g, db = piece.b - color.b;
        uint32_t distance = (int32_t)dr * dr + (int32_t)dg * dg + (int32_t)db * db;
        if (distance < bestDistance) {
            best = type;
            bestDistance = distance;
        }
    }
    return best;
}

// Turns the pile into blocks, each column taking the piece color nearest its rainbow color.
void startSettling()
{
    uint8_t offset = life::colorOffset();
    for (uint8_t col = 0; col < tetris::COLS; col++) {
        uint8_t colorIndex = closestPieceType(life::columnColor(leftPixel(col), offset)) + 1;
        for (uint8_t i = 0; i < pileBlocks[col]; i++) {
            uint8_t row = tetris::ROWS - 1 - i;
            tetris::field[row] |= 1 << (col + tetris::WALL_BITS);
            tetris::cellColor[row][col] = colorIndex;
        }
    }
    setMode(SETTLING);
}

void clearDisplay()
{
    for (uint16_t i = 0; i < NUM_LEDS; i++) {
        leds[i] = CRGB::Black;
    }
}

void drawDroppingFrame()
{
    uint32_t elapsed = millis() - modeStartMs;
    uint8_t fadeIn = progress(elapsed, FADE_IN_MS);
    clearDisplay();
    tetris::drawWalls();
    tetris::drawPanel();
    for (uint16_t i = 0; i < NUM_LEDS; i++) {
        leds[i] = tetris::scaled(leds[i], fadeIn);
    }
    FastLED.setBrightness(mix8(life::BRIGHTNESS, tetris::BRIGHTNESS, fadeIn));
    if (!drawFallingCells(fallDistance(elapsed)) && fadeIn == 255) {
        startSettling();
    }
}

// The fallen cells fade into the blocks' colors, and the gaps in partly filled blocks fade in from black.
void drawSettlingFrame()
{
    uint8_t amount = progress(millis() - modeStartMs, SETTLE_MS);
    clearDisplay();
    tetris::drawWalls();
    tetris::drawField();
    tetris::drawPanel();
    uint8_t offset = life::colorOffset();
    for (uint8_t col = 0; col < tetris::COLS; col++) {
        for (uint8_t n = 0; n < 4 * pileBlocks[col]; n++) {
            uint8_t x = pileX(col, n);
            CRGB from = n < pileCells[col] ? life::columnColor(x, offset) : CRGB(CRGB::Black);
            CRGB &pixel = leds[x + pileY(n) * WIDTH];
            pixel = mixColor(from, pixel, amount);
        }
    }
    if (amount == 255) {
        tetris::beginPlay();
        setMode(TETRIS);
    }
}

// ---- Tetris to Life: the final screen becomes the Life board ----

void startFadingToLife()
{
    for (uint8_t y = 0; y < HEIGHT; y++) {
        uint32_t row = 0;
        for (uint8_t x = 0; x < WIDTH; x++) {
            row |= (uint32_t)isLit(x, y) << x;
        }
        life::board[y] = row;
    }
    fadeDone = 0;
    setMode(FADING_TO_LIFE);
}

// Moves each pixel the same fraction of the way left toward its Life color, which makes a steady
// fade without having to remember the Tetris colors.
void drawFadingToLifeFrame()
{
    uint8_t done = progress(millis() - modeStartMs, FADE_TO_LIFE_MS);
    uint8_t step = done == 255 ? 255 : (uint16_t)(done - fadeDone) * 255 / (255 - fadeDone);
    fadeDone = done;
    uint8_t offset = life::colorOffset();
    for (uint8_t x = 0; x < WIDTH; x++) {
        CRGB target = life::columnColor(x, offset);
        for (uint8_t y = 0; y < HEIGHT; y++) {
            if (life::isAlive(x, y)) {
                CRGB &pixel = leds[x + y * WIDTH];
                pixel = mixColor(pixel, target, step);
            }
        }
    }
    FastLED.setBrightness(mix8(tetris::BRIGHTNESS, life::BRIGHTNESS, done));
    if (done == 255) {
        life::start();
        setMode(LIFE);
    }
}

void setup()
{
    FastLED.addLeds<NEOPIXEL, DATA_PIN>(leds, NUM_LEDS);  // initializes the FastLED library
    FastLED.setBrightness(life::BRIGHTNESS);
    FastLED.clear(true);

    // An unconnected analog pin reads as noise, but a single reading has only 1024 possible
    // values, so fold several readings into the seed.
    uint32_t seed = 0;
    for (uint8_t i = 0; i < 32; i++) {
        seed = (seed << 1) ^ analogRead(A0);
    }
    randomSeed(seed);

    tetris::buildShapes();
    life::randomizeBoard();  // only the very first run starts from a random board
    life::start();
    setMode(LIFE);
}

void loop()
{
    switch (mode) {
        case LIFE:
            if (!life::frame()) {
                startDropping();
            }
            break;
        case DROPPING:
            drawDroppingFrame();
            break;
        case SETTLING:
            drawSettlingFrame();
            break;
        case TETRIS:
            if (!tetris::frame()) {
                startFadingToLife();
            }
            break;
        case FADING_TO_LIFE:
            drawFadingToLifeFrame();
            break;
    }
    FastLED.show();
}
