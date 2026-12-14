// Conway's Game of Life with a scrolling rainbow, shown one frame at a time. Each run starts from
// whatever is on the board, and ends once the board settles into a cycle.
#pragma once

#include "display.h"

namespace life {

static_assert(WIDTH == 32, "each board row is stored as the bits of one uint32_t");

const int MAX_GENERATIONS = 2000;         // gives up on runs that never settle into a detectable cycle
const int SHOWCASE_GENERATIONS = 125;     // how long to keep showing a board once it starts cycling
const uint8_t HISTORY_LENGTH = 64;        // longest detectable cycle period; costs 4 bytes of RAM each
const uint8_t FRAMES_PER_GENERATION = 6;  // the color animation runs this many times faster than the game
const uint8_t COLOR_SCROLL_MS = 8;        // milliseconds per step of the scrolling rainbow
const uint8_t BRIGHTNESS = 5;

const CRGBPalette16 colorPalette = RainbowColors_p;  // PartyColors_p;  // ForestColors_p;  // CloudColors_p;  // OceanColors_p;

// One bit per cell: bit x of board[y] is the cell at column x of row y.
uint32_t board[HEIGHT];

// Hashes of recent generations, used to detect when the board starts repeating itself.
uint32_t recentHashes[HISTORY_LENGTH];
uint8_t recentHashCount;
uint8_t nextHashSlot;

bool cycling;
int generationsLeft;
uint8_t framesShown;  // of the current generation

bool isAlive(uint8_t x, uint8_t y)
{
    return (board[y] >> x) & 1;
}

void randomizeBoard()
{
    for (uint8_t y = 0; y < HEIGHT; y++) {
        board[y] = ((uint32_t)random(0x10000) << 16) | random(0x10000);
    }
}

// Adds three bitmasks column by column: bit x of `ones` and `twos` holds the 0-3 count for column x.
void addBits(uint32_t a, uint32_t b, uint32_t c, uint32_t &ones, uint32_t &twos)
{
    ones = a ^ b ^ c;
    twos = (a & b) | (c & (a ^ b));
}

// Computes the next generation of a whole row at once, counting all 32 cells' neighbors in parallel.
uint32_t nextRow(uint32_t above, uint32_t row, uint32_t below)
{
    // Shifting a row by one bit lines each cell up with its west (<<) or east (>>) neighbor.
    // Bits shifted past either edge are dropped, so off-board neighbors count as dead.
    uint32_t aboveOnes, aboveTwos, belowOnes, belowTwos;
    addBits(above << 1, above, above >> 1, aboveOnes, aboveTwos);
    addBits(below << 1, below, below >> 1, belowOnes, belowTwos);
    uint32_t sideOnes = (row << 1) ^ (row >> 1);
    uint32_t sideTwos = (row << 1) & (row >> 1);

    uint32_t ones, carry, twos, fours;
    addBits(aboveOnes, sideOnes, belowOnes, ones, carry);
    addBits(aboveTwos, sideTwos, belowTwos, twos, fours);

    // neighbors = ones + 2 * (twos + carry) + 4 * fours, which is 2 or 3 exactly when
    // fours is 0 and only one of twos and carry is set.
    uint32_t twoOrThree = ~fours & (twos ^ carry);

    // 3 neighbors: a cell is born or survives. 2 neighbors: a live cell survives.
    return twoOrThree & (ones | row);
}

void stepBoard()
{
    uint32_t above = 0;
    for (uint8_t y = 0; y < HEIGHT; y++) {
        uint32_t row = board[y];
        uint32_t below = (y + 1 < HEIGHT) ? board[y + 1] : 0;
        board[y] = nextRow(above, row, below);
        above = row;
    }
}

uint32_t hashBoard()  // MurmurHash3 (x86, 32-bit)
{
    uint32_t h = 0;
    for (uint8_t y = 0; y < HEIGHT; y++) {
        uint32_t k = board[y] * 0xcc9e2d51;
        k = (k << 15) | (k >> 17);
        h ^= k * 0x1b873593;
        h = (h << 13) | (h >> 19);
        h = h * 5 + 0xe6546b64;
    }
    h ^= h >> 16;
    h *= 0x85ebca6b;
    h ^= h >> 13;
    h *= 0xc2b2ae35;
    h ^= h >> 16;
    return h;
}

void forgetHistory()
{
    recentHashCount = 0;
    nextHashSlot = 0;
}

// Records the current board and reports whether it matches any of the previous HISTORY_LENGTH
// generations. Each board is fully determined by the one before it, so once any board repeats,
// the game is locked into that cycle forever. Two different boards sharing a hash is about a
// 1 in 4 billion chance per comparison, and at worst would end one run a little early.
bool repeatsRecentGeneration()
{
    uint32_t hash = hashBoard();
    bool repeated = false;
    for (uint8_t i = 0; i < recentHashCount; i++) {
        if (recentHashes[i] == hash) {
            repeated = true;
            break;
        }
    }

    recentHashes[nextHashSlot] = hash;
    nextHashSlot = (nextHashSlot + 1) % HISTORY_LENGTH;
    if (recentHashCount < HISTORY_LENGTH) {
        recentHashCount++;
    }
    return repeated;
}

uint8_t colorOffset()
{
    return millis() / COLOR_SCROLL_MS;
}

CRGB columnColor(uint8_t x, uint8_t offset)
{
    return ColorFromPalette(colorPalette, x * (256 / WIDTH) + offset, 255);
}

void drawBoard()
{
    uint8_t offset = colorOffset();
    uint32_t columnMask = 1;
    for (uint8_t x = 0; x < WIDTH; x++) {
        CRGB color = columnColor(x, offset);
        for (uint8_t y = 0; y < HEIGHT; y++) {
            leds[x + y * WIDTH] = (board[y] & columnMask) ? color : CRGB::Black;
        }
        columnMask <<= 1;
    }
}

// Begins a run from whatever is on the board.
void start()
{
    forgetHistory();
    cycling = false;
    generationsLeft = MAX_GENERATIONS;
    framesShown = 0;
}

// Draws the next frame. Returns false once the run is over, leaving its last generation on the board.
bool frame()
{
    if (framesShown == 0 && !cycling && repeatsRecentGeneration()) {
        cycling = true;
        generationsLeft = SHOWCASE_GENERATIONS;
    }
    drawBoard();
    if (++framesShown < FRAMES_PER_GENERATION) {
        return true;
    }
    framesShown = 0;
    if (--generationsLeft == 0) {  // to let a run continue until it cycles, only decrement while cycling
        return false;
    }
    stepBoard();
    return true;
}

}  // namespace life
