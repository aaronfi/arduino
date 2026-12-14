#include <algorithm>
#include <vector>

#include "test_helpers.h"
#include "tetris_of_life/tetris_of_life.ino"

const uint32_t FRAME_MS = 34;  // about how long a frame takes on the Mega, mostly sending it to the LEDs

static void nextFrame()
{
    fakeMillis += FRAME_MS;
    loop();
}

static void clearLifeBoard()
{
    memset(life::board, 0, sizeof life::board);
}

static void setCell(int x, int y)
{
    life::board[y] |= 1u << x;
}

static int litPixels()
{
    int count = 0;
    for (int y = 0; y < HEIGHT; y++)
        for (int x = 0; x < WIDTH; x++) count += isLit(x, y);
    return count;
}

static bool hasBlock(int row, int col)
{
    return tetris::field[row] & (1 << (col + tetris::WALL_BITS));
}

// Ends the current Life run right away, then runs the drop until Tetris starts. Returns the frames it took.
static int dropIntoTetris()
{
    life::start();
    life::generationsLeft = 1;
    life::framesShown = life::FRAMES_PER_GENERATION - 1;
    mode = LIFE;
    nextFrame();
    CHECK(mode == DROPPING, "the cells start falling once the Life run ends");
    int frames = 0;
    while (mode != TETRIS && frames < 1000) {
        nextFrame();
        frames++;
    }
    return frames;
}

static void testDropBuildsPile()
{
    srandom(1);
    clearLifeBoard();
    // Column 3 of the well is pixel columns 7-8: five cells make two blocks.
    setCell(7, 0);
    setCell(8, 5);
    setCell(7, 10);
    setCell(7, 11);
    setCell(8, 31);  // on the floor row, so it pops up into the pile
    setCell(0, 12);  // in the left wall, so it falls into column 0
    for (int y = 0; y < 4; y++) setCell(21, y * 7);   // right wall, four cells: one block in column 9
    for (int y = 0; y < 30; y++) setCell(11, y);      // column 5: 30 cells, more than the pile can hold
    for (int y = 0; y < 3; y++) setCell(25, y * 9);   // above the side panel: they fall off the display

    int liveCells = 0;
    for (auto row : life::board) liveCells += __builtin_popcount(row);
    life::start();
    life::generationsLeft = 1;
    life::framesShown = life::FRAMES_PER_GENERATION - 1;
    mode = LIFE;
    nextFrame();
    int frames = 0, maxWellPixels = 0;
    while (mode == DROPPING && frames < 1000) {
        nextFrame();
        frames++;
        int wellPixels = 0;
        for (int y = 0; y < tetris::FIELD_BOTTOM; y++)
            for (int x = tetris::FIELD_LEFT; x < tetris::FIELD_RIGHT; x++) wellPixels += isLit(x, y);
        maxWellPixels = std::max(maxWellPixels, wellPixels);
    }
    printf("  the cells fell for %d frames (%.2f s)\n", frames, frames * FRAME_MS / 1000.0);
    CHECK(mode == SETTLING, "the fallen cells settle into blocks");
    CHECK(frames * FRAME_MS <= 1200, "the fall should be quick, took %d ms", frames * FRAME_MS);
    CHECK(maxWellPixels <= liveCells, "cells don't multiply as they fall (%d pixels from %d cells)", maxWellPixels,
          liveCells);
    for (int y = 0; y < HEIGHT; y++)
        CHECK(leds[25 + y * WIDTH] != life::columnColor(25, life::colorOffset()),
              "the cells above the side panel fell off the display, but one is at y = %d", y);

    // After the fall, the pile is exactly where the cells came to rest.
    CHECK(isLit(7, 30) && isLit(8, 30) && isLit(7, 29) && isLit(8, 29) && isLit(7, 28) && !isLit(8, 28),
          "five cells stack two to a row in column 3");

    while (mode == SETTLING) nextFrame();
    CHECK(mode == TETRIS, "Tetris starts once the blocks settle");
    const int BOTTOM = tetris::ROWS - 1;
    for (int row = 0; row < tetris::ROWS; row++) {
        for (int col = 0; col < tetris::COLS; col++) {
            int height = BOTTOM - row + 1;
            bool expected = (col == 3 && height <= 2) || (col == 0 && height == 1) || (col == 9 && height == 1) ||
                            (col == 5 && height <= MAX_PILE_ROWS);
            CHECK(hasBlock(row, col) == expected, "row %d column %d: block %s", row, col,
                  expected ? "missing" : "unexpected");
            CHECK((tetris::cellColor[row][col] != 0) == expected, "row %d column %d: color doesn't match field", row,
                  col);
        }
    }
    CHECK(tetris::state == tetris::PLAYING && tetris::lines == 0 && tetris::level == 1,
          "a fresh game starts on top of the pile");
    CHECK(FastLED.brightness == tetris::BRIGHTNESS, "the display is at Tetris brightness");
}

static void testFullRowFromPileClears()
{
    srandom(2);
    clearLifeBoard();
    for (int col = 0; col < tetris::COLS; col++) setCell(leftPixel(col), 3 + col);
    dropIntoTetris();
    CHECK(tetris::state == tetris::CLEARING && tetris::clearingRows == 1UL << (tetris::ROWS - 1),
          "a full bottom row starts clearing right away");
    while (tetris::state == tetris::CLEARING) nextFrame();
    CHECK(tetris::lines == 1 && tetris::stackHeight() == 0, "the full row is cleared before the first piece");
}

static void testEmptyBoardDrop()
{
    srandom(3);
    clearLifeBoard();
    int frames = dropIntoTetris();
    CHECK(mode == TETRIS && tetris::stackHeight() == 0, "an empty Life board leads to an empty well");
    CHECK(frames * FRAME_MS < 1500, "with nothing to fall, the walls still just fade in (%d ms)", frames * FRAME_MS);
}

static void testNoGhostPiece()
{
    srandom(4);
    tetris::newGame();
    tetris::beginPlay();
    tetris::drawFrame();
    // A new piece starts in the hidden rows above the well, and nothing marks where it will land.
    for (int y = 1; y < tetris::FIELD_BOTTOM; y++)
        for (int x = tetris::FIELD_LEFT; x < tetris::FIELD_RIGHT; x++)
            CHECK(!isLit(x, y), "pixel (%d, %d) should be empty", x, y);
}

static void testMeter()
{
    srandom(5);
    tetris::newGame();
    tetris::lines = 3;
    clearDisplay();
    tetris::drawPanel();
    int x = tetris::PANEL_LEFT + 1;
    CRGB full = tetris::levelColor(), empty = tetris::scaled(full, tetris::METER_EMPTY_SCALE);
    for (int i = 0; i < tetris::LINES_PER_LEVEL * tetris::METER_ROWS_PER_LINE; i++) {
        CRGB expected = i < 3 * tetris::METER_ROWS_PER_LINE ? full : empty;
        CHECK(leds[x + (tetris::METER_BOTTOM - i) * WIDTH] == expected, "meter row %d", i);
    }
}

// Plays Tetris to the end, then checks that Life starts from exactly the final screen.
static void testTetrisEndBecomesLifeBoard()
{
    srandom(6);
    clearLifeBoard();
    dropIntoTetris();
    while (mode == TETRIS) nextFrame();
    CHECK(mode == FADING_TO_LIFE, "the fade to Life starts when Tetris ends");
    CHECK(tetris::state == tetris::GAME_OVER, "the game really is over");
    CHECK(!tetris::gameOverDimmed(), "the final screen isn't caught mid-blink");
    for (int y = 0; y < HEIGHT; y++)
        for (int x = 0; x < WIDTH; x++)
            CHECK(life::isAlive(x, y) == isLit(x, y), "pixel (%d, %d) doesn't match the final Tetris screen", x, y);
    CHECK(life::isAlive(0, 0) && life::isAlive(10, tetris::FIELD_BOTTOM) && life::isAlive(tetris::FIELD_RIGHT, 0),
          "the walls are part of the Life board");
    CHECK(life::isAlive(tetris::PANEL_LEFT + 1, tetris::METER_BOTTOM), "the side panel is part of the Life board");

    uint32_t start[HEIGHT];
    memcpy(start, life::board, sizeof start);
    int frames = 0, lit = litPixels();
    bool steady = true;
    while (mode == FADING_TO_LIFE && frames < 1000) {
        nextFrame();
        frames++;
        steady &= litPixels() == lit;
    }
    printf("  the fade to Life took %d frames (%.2f s)\n", frames, frames * FRAME_MS / 1000.0);
    CHECK(mode == LIFE, "Life starts after the fade");
    CHECK(steady, "no pixels turn on or off during the fade");
    CHECK(memcmp(start, life::board, sizeof start) == 0, "the board doesn't change during the fade");
    uint8_t offset = life::colorOffset();
    for (int y = 0; y < HEIGHT; y++)
        for (int x = 0; x < WIDTH; x++)
            if (life::isAlive(x, y))
                CHECK(leds[x + y * WIDTH] == life::columnColor(x, offset), "pixel (%d, %d) ends the fade in its Life color",
                      x, y);
    CHECK(FastLED.brightness == life::BRIGHTNESS, "the display is at Life brightness");
}

static double percentile(std::vector<double> v, double p)
{
    std::sort(v.begin(), v.end());
    return v[(size_t)(p * (v.size() - 1))];
}

// Runs the whole show from power-on, through many Life and Tetris turns.
static void testEndlessCycle()
{
    const int CYCLES = 60;
    fakeMillis = 0;
    setup();
    srandom(77);
    std::vector<double> lifeMinutes, tetrisMinutes, dropSeconds, fadeSeconds, startHeights;
    std::vector<int> tetrisLevels;
    int stalls = 0;
    Mode prev = mode;
    uint32_t since = fakeMillis;
    while ((int)tetrisMinutes.size() < CYCLES) {
        nextFrame();
        if (mode == prev) {
            if (fakeMillis - since > 20 * 60 * 1000UL) {  // nothing should last 20 minutes
                stalls++;
                break;
            }
            continue;
        }
        double seconds = (fakeMillis - since) / 1000.0;
        switch (prev) {
            case LIFE: lifeMinutes.push_back(seconds / 60); break;
            case DROPPING: dropSeconds.push_back(seconds); break;
            case SETTLING:
                dropSeconds.back() += seconds;
                startHeights.push_back(tetris::stackHeight());
                break;
            case TETRIS:
                tetrisMinutes.push_back(seconds / 60);
                tetrisLevels.push_back(tetris::level);
                break;
            case FADING_TO_LIFE: fadeSeconds.push_back(seconds); break;
        }
        static const Mode NEXT[] = {DROPPING, SETTLING, TETRIS, FADING_TO_LIFE, LIFE};
        CHECK(mode == NEXT[prev], "mode %d was followed by mode %d", prev, mode);
        prev = mode;
        since = fakeMillis;
    }
    std::vector<double> levels(tetrisLevels.begin(), tetrisLevels.end());
    printf("  %d cycles\n", CYCLES);
    printf("  Tetris minutes:  10%% %.1f   median %.1f   90%% %.1f   max %.1f   (final level: median %.0f)\n",
           percentile(tetrisMinutes, 0.1), percentile(tetrisMinutes, 0.5), percentile(tetrisMinutes, 0.9),
           percentile(tetrisMinutes, 1), percentile(levels, 0.5));
    printf("  Life minutes:    10%% %.1f   median %.1f   90%% %.1f   max %.1f\n", percentile(lifeMinutes, 0.1),
           percentile(lifeMinutes, 0.5), percentile(lifeMinutes, 0.9), percentile(lifeMinutes, 1));
    printf("  fallen pile height (rows): median %.0f   max %.0f\n", percentile(startHeights, 0.5),
           percentile(startHeights, 1));
    printf("  fall + settle: max %.2f s;   fade to Life: max %.2f s\n", percentile(dropSeconds, 1),
           percentile(fadeSeconds, 1));
    CHECK(stalls == 0, "the show got stuck in mode %d", prev);
    CHECK(percentile(tetrisMinutes, 0.5) >= 1.6 && percentile(tetrisMinutes, 0.5) <= 2.4,
          "Tetris games should last about two minutes");
    CHECK(percentile(tetrisMinutes, 0.9) <= 3, "Tetris games drag on too long");
    CHECK(percentile(dropSeconds, 1) <= 2, "the fall into the well takes too long");
}

int main()
{
    tetris::buildShapes();
    testDropBuildsPile();
    testFullRowFromPileClears();
    testEmptyBoardDrop();
    testNoGhostPiece();
    testMeter();
    testTetrisEndBecomesLifeBoard();
    testEndlessCycle();
    return finishTests();
}
