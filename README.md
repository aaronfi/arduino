# 32x32 LED Matrix Projects

A collection of standalone animations for a homemade 32x32 RGB LED display: four LED panels stitched
into one square, driven by an Arduino Mega 2560 using [FastLED](https://github.com/FastLED/FastLED).

## Hardware

- **Board:** Arduino Mega 2560 Rev3 (ATmega2560, 16 MHz, 256 KB flash, **8 KB RAM**)
- **Display:** 1024 WS2812-style ("NEOPIXEL") LEDs in a 32x32 grid, with data on pin 2

## Repository layout

The folder is laid out as an Arduino sketchbook. Point the Arduino IDE's sketchbook location at it
(Settings → Sketchbook location) so the sketches can find the shared code in `libraries/`.

| Folder | What it is |
|---|---|
| `conways_game_of_life/` | Conway's Game of Life with a scrolling rainbow; restarts once the board settles into a cycle |
| `marquee_with_subpixel_rendering/` | Two colored bars sliding past each other with smooth, fractional-pixel motion |
| `meteor_shower/` | Meteor animation adapted from Chemdoc77 / Jon Burroughs (marked as a work in progress) |
| `moving_image_arlo/`, `moving_image_procore/`, `moving_image_arlo_and_procore/` | 16x16 images bouncing around the screen |
| `moving_image_qbert/` | Two-frame Q\*bert animation drifting around the screen |
| `rainbow_with_beats/` | Rainbow whose offset pulses to two sine-wave beats |
| `sweeping_glitter/` | A colored dot sweeping back and forth with fading trails |
| `tetris/` | A computer player plays Tetris, speeding up until the stack overflows, then starts over |
| `tetris_of_life/` | Conway's Game of Life and Tetris taking turns forever, each starting from where the other left off |
| `three_spinning_spotlights/` | Red, green, and blue spotlights orbiting and blending |
| `libraries/config/` | `config.h`, which defines `NUM_LEDS` (1024) for every sketch and library |
| `libraries/CustomCRGBArray/` | Maps (x, y) pixel positions to the panel's wiring order (see below) |
| `libraries/images_*/` | Image data for the `moving_image_*` sketches, stored in flash with `PROGMEM` |
| `libraries/FastLED/` | Vendored copy of FastLED 3.10.1 |
| `test/` | Host-side tests and a command-line compiler setup (see [Testing](#testing)) |

## Pixel addressing: `CustomCRGBArray`

The panel's LEDs aren't wired in reading order, so sketches use `CustomCRGBArray<NUM_LEDS>`
instead of FastLED's `CRGBArray`. Its `[]` operator takes the logical index `x + y * 32` and
translates it to the LED's position along the strip:

```cpp
CustomCRGBArray<NUM_LEDS> leds;
leds[x + y * 32] = CRGB::Red;
```

The strip is wired as two 16-column serpentines, starting at the bottom-left corner. LEDs 0–511
snake through the left half from row 31 up to row 0, and LEDs 512–1023 snake back down through the
right half. In both halves, even rows run right to left. Row 0 is the top of the display. The
mapping is a short formula in `CustomCRGBArray.h`. It replaced an earlier 1024-entry lookup table,
which had the display upside down (rotated 180°). That table is kept as a test fixture in
`test/host/fixtures/panel_wiring.h`.

Only `[]` is remapped. FastLED functions that take the whole array, such as `fill_rainbow`,
`fill_solid`, and `fadeToBlackBy`, still see the LEDs in wiring order. That's fine for whole-screen
effects but not for anything positional.

## Working within 8 KB of RAM

The LED buffer alone takes 3 KB (1024 LEDs × 3 bytes), so RAM runs out long before flash does. A
few things worth knowing on the Mega:

- **`const` arrays still live in RAM** unless marked `PROGMEM` and read back with
  `pgm_read_byte` / `pgm_read_word` / `pgm_read_dword`. The image libraries do this.
- **`int` is 16 bits**, so it can't hold a packed row of 32 pixels. Use `uint32_t`.
- The "Global variables" figure the compiler reports doesn't include stack usage. Large local
  arrays take that space at runtime, so leave headroom.

## Conway's Game of Life

Each run starts from a random board (50% alive). It ends 125 generations after the board starts
repeating itself, or after 2000 generations if it never settles into a cycle short enough to
detect. Cells beyond the edges count as dead, so gliders crash into the walls instead of wrapping.

- **Board storage:** one bit per cell, stored as a `uint32_t` per row (128 bytes total). Each new
  generation is computed a whole row at a time using bitwise addition, in place, with no second
  copy of the board.
- **Cycle detection:** each generation is reduced to a 4-byte hash and compared against the
  previous 64 generations. This catches any cycle with a period of up to 64, at exactly the
  generation where it first repeats. In testing, the longest period that showed up from random
  starting boards was 14. Two different boards sharing a hash is about a 1-in-4-billion chance
  per comparison, and the worst outcome is a run ending a little early.
- **Tuning knobs:** the constants at the top of the sketch (`MAX_GENERATIONS`,
  `SHOWCASE_GENERATIONS`, `HISTORY_LENGTH`, `FRAMES_PER_GENERATION`, `COLOR_SCROLL_MS`).
- **Random seed:** taken from noise on analog pin A0, which should be left unconnected.

## Tetris

A computer player plays a standard game of Tetris, as a showcase. It builds the stack up to about
half the well's height and clears it four rows at a time. Every 10 rows cleared, the level goes up
and pieces fall faster. Eventually the player can't keep up, the stack overflows, and after a few
seconds a new game starts. A game usually lasts 3 to 5 minutes.

- **Layout:** the well is the standard 10 columns wide but 15 rows tall, with each block drawn as
  2x2 pixels, inside a one-pixel wall. New pieces appear just above the well and slide into view.
  The side panel shows the next piece, the level number, and a meter of rows cleared toward the
  next level. The walls change color with each level.
- **Eye candy:** a dim outline shows where the falling piece will land. Pieces glide down half a
  block at a time and flash as they lock. Full rows blink and then vanish from the middle outward.
  Clearing four rows at once sends a rainbow around the walls.
- **The player:** it scores every placement it can reach using Pierre Dellacherie's well-known
  board features (holes, bumpiness, wells), adapted to keep the rightmost column open for an I
  piece. It also looks one piece ahead, at the piece in the preview. Before committing, it plays
  out its own moves tick by tick against gravity, so it never heads for a spot it can't reach.
  Its reaction time and move rate are fixed, which is why the rising speed eventually beats it. A
  little randomness in its judgment, plus an occasional second-best choice, keeps it from
  playing the same way every time.
- **Tuning knobs:** the constants at the top of the sketch, including the speed table
  (`GRAVITY_TICKS`), the player's reflexes (`THINK_TICKS`, `MOVE_TICKS`), how fallible it is
  (`JUDGMENT_NOISE`, `BLUNDER_PERCENT`), its strategy weights, and the animation timings. After
  changing any of them, run `test/run_host_tests.sh tetris`. It simulates 200 full games in a
  couple of seconds and prints how long they last, which levels they reach, and how often rows are
  cleared four at a time.
- **Random seed:** taken from noise on analog pin A0, which should be left unconnected.

## Tetris of Life

The two games above, taking turns forever. The code for each game is a copy of its sketch, in
`life.h` and `tetris.h`, wrapped in a namespace and changed to run one frame at a time.
`tetris_of_life.ino` runs the turns and the transitions between them.

- **Life to Tetris:** when a Life run ends, its live cells fall with gravity (about 0.75 seconds
  from the top) while the Tetris walls and side panel fade in. Cells above the well stack up in
  the column beneath them, two to a pixel row, so every four cells fill one block. A partly filled
  block is completed, and cells in a wall fall into the column next to it. Cells above the side
  panel fall off the bottom of the display. Each column of blocks then takes the piece color
  closest to its rainbow color, and the game begins on top of them. If the fallen blocks complete a
  row, it's cleared before the first piece appears.
- **Tetris to Life:** when the stack overflows, it blinks, then holds still for a moment. Every lit
  pixel on that final screen becomes a live cell, including the walls, the next piece, the level
  number, and the meter. The colors fade into Life's rainbow over a second, then Life starts.
- **Changes from the standalone games:** only the very first Life run, at power-on, starts from a
  random board. Tetris levels go up every 4 rows instead of every 10, so a game lasts about 2
  minutes instead of 3 to 5, with the same player and speed table. The lines meter shows 2 pixels
  per row. There's no outline showing where the falling piece will land. Tetris runs at the same
  brightness as Life (5 instead of 25). If the two settings are ever made different, the brightness
  eases between them during the transitions.
- **Tuning knobs:** the transition constants at the top of `tetris_of_life.ino` (`FALL_GRAVITY`,
  `FADE_IN_MS`, `SETTLE_MS`, `MAX_PILE_ROWS`, `FADE_TO_LIFE_MS`), plus each game's own constants
  in `life.h` and `tetris.h`. After changing them, run `test/run_host_tests.sh tetris_of_life`. It
  simulates 60 full turns of each game in a couple of seconds and prints how long they last.

## Testing

Everything under `test/` runs from the command line. None of it needs the Arduino IDE or the
hardware.

```sh
test/run_all.sh             # host tests, then compile every sketch
test/run_host_tests.sh      # host tests only (or name one: test/run_host_tests.sh conways_game_of_life)
test/compile_sketches.sh    # compile every sketch for the Mega (or name specific sketch folders)
```

### Compiling for the Mega

`test/compile_sketches.sh` compiles each sketch for the Mega 2560 against this repo's `libraries/`
folder. It reports flash and RAM usage, plus any compiler warnings from this repo's own code.
Warnings from FastLED and the Arduino core are filtered out. To target a different board, set
`FQBN`, e.g. `FQBN=arduino:avr:uno`.

On first run, it calls `test/setup_arduino_cli.sh`. That downloads pinned versions of arduino-cli
(1.6.0) and the Arduino AVR core (1.8.8) into `test/.toolchain/`, about 420 MB. This setup is
isolated from any Arduino IDE install and works on macOS and Linux. `test/.toolchain/` and the
build output in `test/.build/` are git-ignored.

### Host tests

The tests in `test/host/*_test.cpp` compile the real sketch and library code with your computer's
C++ compiler, so logic can be checked in seconds without uploading anything.

- `test/host/stubs/` holds minimal stand-ins for `FastLED.h` and `Arduino.h`. They record what
  the code does (for example, which LED was set to which color) instead of driving hardware. They
  only cover what the current tests need, so add to them as you test more sketches.
- `test/host/test_helpers.h` provides `CHECK(condition, "message", ...)` and `finishTests()`.
- `custom_crgb_array_test.cpp` checks the pixel mapping against the original wiring table.
- `conways_game_of_life_test.cpp` checks the Game of Life against a simple cell-by-cell reference
  implementation. It also checks that cycles in known patterns and in 1000 random boards are caught
  at the exact generation they begin.
- `tetris_test.cpp` checks the pieces, collisions, row clearing, and drawing. It also checks that
  the player never reverses direction or over-rotates a piece, and that its quick landing
  prediction matches a full tick-by-tick simulation. It then plays 200 games and checks that they
  last a reasonable time, rarely end in the slow early levels, and mostly clear four rows at a
  time from a half-full well.
- `tetris_of_life_test.cpp` checks where fallen cells land and the blocks they make, that Life
  starts from exactly the final Tetris screen, and that there's no landing outline. It then runs
  the whole show through 60 turns of each game, checking that it never stalls and that Tetris
  games last about 2 minutes.

To test another sketch, create `test/host/<sketch>_test.cpp`, `#include "<sketch>/<sketch>.ino"`,
and call its functions directly. The runner picks up any `*_test.cpp` file automatically.
