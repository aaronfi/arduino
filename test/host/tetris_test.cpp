#include <algorithm>
#include <vector>

#include "test_helpers.h"
#include "tetris/tetris.ino"

static int blockCount(uint16_t shape)
{
    return __builtin_popcount(shape);
}

static void clearField()
{
    for (auto &row : field) row = EMPTY_ROW;
    memset(cellColor, 0, sizeof cellColor);
}

static void testShapes()
{
    for (int type = 0; type < PIECE_TYPES; type++) {
        for (int rot = 0; rot < 4; rot++) {
            CHECK(blockCount(shapes[type][rot]) == 4, "piece %d rotation %d has %d blocks", type, rot,
                  blockCount(shapes[type][rot]));
        }
    }
    // Spot-check against the standard (SRS) rotation states.
    CHECK(shapes[0][0] == 0x00F0, "I spawns as a horizontal bar in row 1");
    CHECK(shapes[0][1] == 0x4444, "I turned clockwise is a vertical bar in column 2");
    CHECK(shapes[0][3] == 0x2222, "I turned counterclockwise is a vertical bar in column 1");
    CHECK(shapes[1][0] == shapes[1][1] && shapes[1][0] == 0x0033, "O doesn't change when turned");
    CHECK(shapes[2][1] == 0x0262, "T turned clockwise points right");  // .#. / .## / .#.
    CHECK(shapes[2][2] == 0x0270, "T turned twice points down");       // ... / ### / .#.
}

static void testFits()
{
    clearField();
    for (int x = -3; x <= 8; x++) {
        CHECK(fits(0, 0, x, 5) == (x >= 0 && x <= 6), "horizontal I at x = %d", x);
    }
    for (int x = -3; x <= 9; x++) {
        CHECK(fits(0, 1, x, 5) == (x >= -2 && x <= 7), "vertical I at x = %d", x);
    }
    CHECK(fits(0, 1, 0, ROWS - 4), "vertical I standing on the floor");
    CHECK(!fits(0, 1, 0, ROWS - 3), "vertical I poking through the floor");
    field[10] |= 1 << (4 + WALL_BITS);
    CHECK(!fits(1, 0, 3, 9), "O overlapping a block");
    CHECK(fits(1, 0, 5, 9), "O beside a block");
}

static void testLineClear()
{
    srandom(1);
    startGame();
    clearField();
    // Bottom four rows full except the last column; a different color in each row.
    for (int r = ROWS - 4; r < ROWS; r++) {
        for (int c = 0; c < COLS - 1; c++) {
            field[r] |= 1 << (c + WALL_BITS);
            cellColor[r][c] = 1 + r % 7;
        }
    }
    field[ROWS - 5] |= 1 << WALL_BITS;  // a leftover block above, which should drop four rows
    cellColor[ROWS - 5][0] = 3;

    piece.type = 0;
    piece.rot = 1;
    piece.x = COLS - 3;  // the vertical I's blocks are in column 2 of its box
    piece.y = ROWS - 4;
    lockPiece();
    CHECK(state == CLEARING, "four full rows start the clearing animation");
    CHECK(clearingRows == 0xFUL << (ROWS - 4), "the bottom four rows are being cleared");
    CHECK(celebrateLeft == CELEBRATE_TICKS, "four rows at once sets off the celebration");
    for (unsigned i = 0; i < CLEAR_TICKS && state == CLEARING; i++) tick();
    CHECK(state == PLAYING, "play resumes after the animation");
    CHECK(lines == 4, "four lines counted, got %d", lines);
    CHECK(field[ROWS - 1] == (EMPTY_ROW | 1 << WALL_BITS) && cellColor[ROWS - 1][0] == 3,
          "the leftover block dropped to the floor with its color");
    for (int r = 0; r < ROWS - 1; r++) {
        CHECK(field[r] == EMPTY_ROW, "row %d should be empty", r);
    }
}

static void testLevelsSpeedUp()
{
    for (int lvl = 2; lvl <= GRAVITY_LEVELS + 3; lvl++) {
        setLevel(lvl - 1);
        uint8_t before = gravityTicks;
        setLevel(lvl);
        CHECK(gravityTicks <= before && gravityTicks >= 1, "level %d gravity %d after %d", lvl, gravityTicks, before);
    }
}

// Within each piece's fall, the player never reverses direction or wastes turns.
static void testPlayerMovesPurposefully()
{
    srandom(7);
    startGame();
    int reversals = 0, wastedTurns = 0, pieces = 0;
    for (int game = 0; game < 5; game++) {
        Falling prev = piece;
        int dir = 0, turns = 0;
        while (state != GAME_OVER) {
            tick();
            if (state != PLAYING) continue;
            if (piece.inputWait == THINK_TICKS) {  // only true on the tick a piece appears
                pieces++;
                dir = 0;
                turns = 0;
            } else if (piece.rot != prev.rot) {
                if (++turns == 3) wastedTurns++;
            } else if (piece.x != prev.x) {
                int step = piece.x > prev.x ? 1 : -1;
                if (dir && step != dir) reversals++;
                dir = step;
            }
            prev = piece;
        }
        startGame();
    }
    printf("  %d pieces checked\n", pieces);
    CHECK(reversals == 0, "the player reversed direction %d times", reversals);
    CHECK(wastedTurns == 0, "the player turned a piece more than twice %d times", wastedTurns);
}

// Levels up to this are slow enough that the player can reach anywhere; past it, speed takes over.
const int CALM_LEVELS = 6;

// The planner's shortcut for where a piece lands agrees with simulating every tick.
static void testPlayOutMatchesFullSimulation()
{
    srandom(9);
    startGame();
    int compared = 0, mismatches = 0;
    while (compared < 20000) {
        tick();
        if (state == GAME_OVER) startGame();
        if (state != PLAYING || piece.inputWait != THINK_TICKS) continue;
        uint8_t surface[COLS];
        findSurface(field, surface);
        for (int rot = 0; rot < 4; rot++) {
            for (int x = -WALL_BITS; x <= COLS; x++) {
                Falling quick = piece, full = piece;
                quick.targetRot = full.targetRot = rot;
                quick.targetX = full.targetX = x;
                playOut(quick, surface);
                while (!stepFalling(full)) {
                }
                compared++;
                mismatches += quick.x != full.x || quick.y != full.y || quick.rot != full.rot;
            }
        }
    }
    CHECK(mismatches == 0, "%d of %d landings differ from the full simulation", mismatches, compared);
}

struct GameStats {
    double minutes;
    int level, lines;
    int calmLines, calmTetrisLines;          // in the calm levels: rows cleared, and those cleared four at a time
    std::vector<int> calmHeightBeforeClear;  // visible stack height just before each clear, in the calm levels
    long calmHeightSum, calmPieces;          // stack height when each piece appears, in the calm levels
};

static GameStats playOneGame()
{
    GameStats stats{};
    startGame();
    long ticks = 0;
    State prevState = state;
    while (state != GAME_OVER && ticks < 60L * 60 * 100) {
        tick();
        ticks++;
        bool calm = level <= CALM_LEVELS;
        if (calm && state == CLEARING && prevState != CLEARING) {
            int rows = __builtin_popcount(clearingRows);
            stats.calmLines += rows;
            stats.calmTetrisLines += rows == 4 ? 4 : 0;
            stats.calmHeightBeforeClear.push_back(std::min<int>(stackHeight(), VISIBLE_ROWS));
        }
        if (calm && state == PLAYING && piece.inputWait == THINK_TICKS) {
            stats.calmHeightSum += stackHeight();
            stats.calmPieces++;
        }
        prevState = state;
    }
    stats.minutes = ticks * TICK_MS / 60000.0;
    stats.level = level;
    stats.lines = lines;
    return stats;
}

static double percentile(std::vector<double> v, double p)
{
    std::sort(v.begin(), v.end());
    return v[(size_t)(p * (v.size() - 1))];
}

static void testWholeGames()
{
    const int GAMES = 200;
    std::vector<double> minutes, lines;
    long calmLines = 0, calmTetrisLines = 0, calmClears = 0, calmClearsFromHalfway = 0, heightSum = 0, pieces = 0;
    std::vector<int> levelCounts(40);
    for (int g = 0; g < GAMES; g++) {
        srandom(5000 + g);
        GameStats s = playOneGame();
        minutes.push_back(s.minutes);
        lines.push_back(s.lines);
        levelCounts[std::min(s.level, 39)]++;
        calmLines += s.calmLines;
        calmTetrisLines += s.calmTetrisLines;
        for (int h : s.calmHeightBeforeClear) {
            calmClears++;
            calmClearsFromHalfway += h * 2 >= VISIBLE_ROWS;
        }
        heightSum += s.calmHeightSum;
        pieces += s.calmPieces;
    }
    double tetrisShare = 100.0 * calmTetrisLines / calmLines;
    double halfwayShare = 100.0 * calmClearsFromHalfway / calmClears;
    double averageHeight = (double)heightSum / pieces;
    printf("  %d games\n", GAMES);
    printf("  minutes:  10%% %.1f   median %.1f   90%% %.1f   max %.1f\n", percentile(minutes, 0.1),
           percentile(minutes, 0.5), percentile(minutes, 0.9), percentile(minutes, 1));
    printf("  lines:    10%% %.0f   median %.0f   90%% %.0f\n", percentile(lines, 0.1), percentile(lines, 0.5),
           percentile(lines, 0.9));
    printf("  final level:");
    for (int l = 1; l < 40; l++)
        if (levelCounts[l]) printf("  %d (x%d)", l, levelCounts[l]);
    printf("\n");
    printf("  levels 1-%d: %.0f%% of rows cleared four at a time; %.0f%% of clears from a half-full well or higher;\n"
           "              average stack %.1f of %d rows\n",
           CALM_LEVELS, tetrisShare, halfwayShare, averageHeight, VISIBLE_ROWS);

    int earlyEnds = 0;
    for (int l = 1; l <= CALM_LEVELS; l++) earlyEnds += levelCounts[l];
    CHECK(percentile(minutes, 1) < 60, "a game never ended");
    CHECK(earlyEnds <= GAMES / 20, "%d games ended in the calm levels", earlyEnds);
    CHECK(percentile(minutes, 0.5) >= 3, "games end too soon");
    CHECK(percentile(minutes, 0.9) <= 8, "games drag on too long");
    CHECK(tetrisShare >= 55, "the player should mostly clear four rows at a time");
    CHECK(halfwayShare >= 60, "the well should fill up to halfway before clears");
}

static void testGameOverRestarts()
{
    srandom(3);
    startGame();
    while (state != GAME_OVER) tick();
    for (unsigned i = 0; i + 1 < GAME_OVER_TICKS; i++) tick();
    CHECK(state == GAME_OVER, "the game-over sequence lasts GAME_OVER_TICKS");
    tick();
    CHECK(state == PLAYING && lines == 0 && level == 1 && stackHeight() == 0, "a fresh game starts after game over");
}

static void testDrawing()
{
    srandom(11);
    startGame();
    clearField();
    cellColor[ROWS - 1][0] = 5;  // a red Z block in the bottom-left corner
    field[ROWS - 1] |= 1 << WALL_BITS;
    drawFrame();
    CRGB wall = scaled(levelColor(), WALL_SCALE);
    CHECK(leds[0 + 0 * WIDTH] == wall && leds[0 + 31 * WIDTH] == wall && leds[21 + 31 * WIDTH] == wall &&
              leds[21 + 0 * WIDTH] == wall && leds[10 + 31 * WIDTH] == wall,
          "walls and floor are drawn");
    CRGB red = PIECE_COLORS[4];
    CHECK(leds[1 + 29 * WIDTH] == red && leds[2 + 29 * WIDTH] == red && leds[1 + 30 * WIDTH] == red,
          "the corner block fills pixels (1-2, 29-30)");
    CHECK(leds[2 + 30 * WIDTH] == scaled(red, CELL_SHADE_SCALE), "the block's bottom-right pixel is shaded");
    CHECK(leds[3 + 29 * WIDTH] == CRGB(CRGB::Black), "the cell beside it is empty");

    // A new piece starts in the hidden rows above the well, but its landing spot shows on the floor.
    CRGB ghost = scaled(PIECE_COLORS[piece.type], GHOST_SCALE);
    bool ghostOnFloor = false;
    for (int x = 3; x < 21; x++) ghostOnFloor |= leds[x + 30 * WIDTH] == ghost;
    for (int y = 1; y < 27; y++)  // pieces start out two rows tall at most, so the outline is below this
        for (int x = 1; x < 21; x++)
            CHECK(leds[x + y * WIDTH] == CRGB(CRGB::Black), "pixel (%d, %d) should be empty", x, y);
    CHECK(ghostOnFloor, "the new piece's landing spot is outlined on the floor");
}

static void testLockOut()
{
    srandom(2);
    startGame();
    piece.type = 0;
    piece.rot = 1;
    piece.x = 0;
    piece.y = -1;  // a vertical I with its top block above the well
    lockPiece();
    CHECK(state == GAME_OVER, "a piece locking above the top of the well ends the game");
}

int main()
{
    buildShapes();
    testShapes();
    testFits();
    testLineClear();
    testLevelsSpeedUp();
    testPlayerMovesPurposefully();
    testPlayOutMatchesFullSimulation();
    testGameOverRestarts();
    testDrawing();
    testLockOut();
    testWholeGames();
    return finishTests();
}
