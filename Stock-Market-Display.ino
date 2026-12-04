/*
 * Stock-Market-Display
 * --------------------
 * A vintage "Wall Street" market board for an Arduino Mega 2560 with an
 * MCUFRIEND 3.5" TFT shield (ILI9486, 480x320, landscape).
 *
 *   +--------------------------------------------------------------+
 *   | Wall Street  MARKET TICKER            (o) LIVE     10:42:07  |  banknote-green header
 *   +==============================+===============================+  gold double rule
 *   | [N][V][D][A]  NVIDIA          | SYMBOL  LAST           CHG    |
 *   | [1][8][2][.][4][5]    /\      | AAPL   [2][3][8][.][1][5] ^0.5%|  split-flap tiles that
 *   | +1.25  +0.69%                 | MSFT   [4][3][1][.][6][0] v0.2%|  flip when prices move
 *   | candlestick chart (graph paper)| ...                           |
 *   +==============================================================+
 *   |  o o o  amber LED dot-matrix ticker tape, scrolling  o o o o  |
 *   +--------------------------------------------------------------+
 *
 * Prices are SIMULATED (random walk with mini-trends) - there is no network
 * connection. The clock starts at the sketch's compile time (__TIME__).
 *
 * The layout is laid out for a 480x320 panel.
 */

#include <Adafruit_GFX.h>
#include <MCUFRIEND_kbv.h>
#include <Fonts/FreeSerifBold12pt7b.h>
#include <Fonts/FreeSerifBold18pt7b.h>

MCUFRIEND_kbv tft;

// ---------------------------------------------------------------------------
// Palette
// ---------------------------------------------------------------------------
#define RGB(r, g, b) ((uint16_t)((((r) & 0xF8U) << 8) | (((g) & 0xFCU) << 3) | ((b) >> 3)))

const uint16_t COL_BG       = RGB(0, 0, 0);
const uint16_t COL_HEADER   = RGB(0, 58, 34);     // banknote green
const uint16_t COL_GOLD     = RGB(212, 175, 55);
const uint16_t COL_GOLD_DIM = RGB(110, 88, 28);
const uint16_t COL_AMBER    = RGB(255, 176, 0);
const uint16_t COL_CREAM    = RGB(245, 235, 210);
const uint16_t COL_CREAM_DIM= RGB(150, 140, 120);
const uint16_t COL_UP       = RGB(40, 220, 80);
const uint16_t COL_DOWN     = RGB(235, 50, 40);
const uint16_t COL_TILE_HI  = RGB(70, 68, 64);    // bevel highlight on a flap
const uint16_t COL_TILE_TOP = RGB(46, 44, 42);
const uint16_t COL_TILE_BOT = RGB(28, 27, 26);
const uint16_t COL_CHART_BG = RGB(0, 16, 9);
const uint16_t COL_GRID     = RGB(0, 62, 32);

// LED dot colours for the ticker tape: [0] = unlit, then lit colours.
enum { DOT_OFF, DOT_AMBER, DOT_CREAM, DOT_GREEN, DOT_RED, DOT_GOLD, DOT_COUNT };
const uint16_t DOT_CORE[DOT_COUNT] = {
    RGB(44, 22, 6), RGB(255, 170, 0), RGB(255, 236, 200),
    RGB(60, 255, 90), RGB(255, 60, 40), RGB(220, 165, 45)
};
const uint16_t DOT_HALO[DOT_COUNT] = {
    RGB(24, 12, 3), RGB(150, 90, 0), RGB(150, 130, 100),
    RGB(20, 130, 40), RGB(140, 25, 15), RGB(110, 80, 20)
};

// ---------------------------------------------------------------------------
// Layout (480 x 320)
// ---------------------------------------------------------------------------
const int16_t SCREEN_W = 480;

const int16_t HEADER_H = 36;
const int16_t CLOCK_X  = 382;
const int16_t LIVE_X   = 318;

const int16_t MID_TOP    = 42;
const int16_t MID_BOTTOM = 259;
const int16_t DIVIDER_X  = 263;

// Featured stock panel (left)
const int16_t FEAT_X       = 8;
const int16_t FEAT_SYM_Y   = 44;
const int16_t FEAT_INFO_X  = 120;
const int16_t FEAT_PRICE_Y = 80;
const int16_t FEAT_CHG_Y   = 124;
const int16_t ARROW_X      = 204;   // big up/down arrow next to the price
const int16_t ARROW_Y      = 84;
const int16_t ARROW_W      = 52;
const int16_t ARROW_H      = 30;

const int16_t CHART_X = 4;
const int16_t CHART_Y = 146;
const int16_t CHART_W = 256;
const int16_t CHART_H = 112;
const int16_t PLOT_X  = CHART_X + 4;
const int16_t SLOT_W  = 10;
const int16_t PTR_X   = 248;              // price pointer column right of the candles
const int16_t PLOT_TOP    = CHART_Y + 7;
const int16_t PLOT_BOTTOM = CHART_Y + CHART_H - 8;

// Quote board (right)
const int16_t BOARD_X    = 266;
const int16_t BOARD_SYM_X= 273;
const int16_t BOARD_TILE_X = 336;
const int16_t BOARD_CHG_X  = 437;
const int16_t ROW_Y0     = 56;
const int16_t ROW_H      = 25;

// Ticker tape (bottom)
const int16_t TAPE_RULE_Y = 262;
const int16_t TAPE_Y      = 272;
const uint8_t DOT_PITCH   = 5;        // 4x4 LED + 1px gap
const uint8_t DOT_SIZE    = 4;
const uint8_t TAPE_ROWS   = 7;
const uint8_t TAPE_COLS   = SCREEN_W / DOT_PITCH;   // 96
const int16_t TAPE_BOTTOM_RULE_Y = TAPE_Y + TAPE_ROWS * DOT_PITCH + 6;

// ---------------------------------------------------------------------------
// Timing
// ---------------------------------------------------------------------------
const unsigned long TAPE_FRAME_MS = 28;    // one LED column per frame
const unsigned long FLIP_FRAME_MS = 45;    // split-flap animation speed
const uint8_t       FLIP_FRAMES   = 4;     // random characters shown before settling
const unsigned long TICK_MIN_MS   = 160;   // a random stock trades every 160-420 ms
const unsigned long TICK_MAX_MS   = 420;
const unsigned long FEATURE_MS    = 8000;  // featured stock rotation
const unsigned long BLINK_MS      = 500;

// ---------------------------------------------------------------------------
// Market data (simulated)
// ---------------------------------------------------------------------------
#define NUM_STOCKS       8
#define NUM_CANDLES      24
#define TICKS_PER_CANDLE 5

enum { C_OPEN, C_HIGH, C_LOW, C_CLOSE };

struct Stock {
    const char *sym;
    const char *name;
    float price;
    float open;
    float hi;
    float lo;
    float drift;                       // short-lived trend, re-rolled each candle
    uint8_t ticksInCandle;
    int16_t candle[NUM_CANDLES][4];    // O/H/L/C in basis points from day open
};

Stock stocks[NUM_STOCKS] = {
    { "AAPL",  "APPLE",     238.15 },
    { "MSFT",  "MICROSOFT", 431.60 },
    { "NVDA",  "NVIDIA",    182.45 },
    { "AMZN",  "AMAZON",    214.80 },
    { "GOOGL", "ALPHABET",  178.25 },
    { "META",  "META",      612.40 },
    { "TSLA",  "TESLA",     348.90 },
    { "NFLX",  "NETFLIX",   112.35 },
};

uint8_t featured = 0;

// ---------------------------------------------------------------------------
// Split-flap displays
// ---------------------------------------------------------------------------
#define FLAP_MAX 7

struct Flap {
    int16_t x, y;
    uint8_t size;      // Adafruit text size of the glyph on each tile
    uint8_t len;       // number of tiles
    uint16_t fg;
    uint8_t frames;    // flip frames still to show
    char shown[FLAP_MAX + 1];
    char target[FLAP_MAX + 1];
};

Flap boardFlap[NUM_STOCKS];
Flap featSym;
Flap featPrice;

// ---------------------------------------------------------------------------
// 5x7 LED font for the ticker tape (column-major, bit 0 = top row)
// ---------------------------------------------------------------------------
#define CH_UP      '\x01'
#define CH_DOWN    '\x02'
#define CH_DIAMOND '\x03'

const uint8_t FONT_DIGITS[10][5] PROGMEM = {
    {0x3E,0x51,0x49,0x45,0x3E}, {0x00,0x42,0x7F,0x40,0x00}, {0x42,0x61,0x51,0x49,0x46},
    {0x21,0x41,0x45,0x4B,0x31}, {0x18,0x14,0x12,0x7F,0x10}, {0x27,0x45,0x45,0x45,0x39},
    {0x3C,0x4A,0x49,0x49,0x30}, {0x01,0x71,0x09,0x05,0x03}, {0x36,0x49,0x49,0x49,0x36},
    {0x06,0x49,0x49,0x29,0x1E}
};
const uint8_t FONT_ALPHA[26][5] PROGMEM = {
    {0x7E,0x11,0x11,0x11,0x7E}, {0x7F,0x49,0x49,0x49,0x36}, {0x3E,0x41,0x41,0x41,0x22},
    {0x7F,0x41,0x41,0x22,0x1C}, {0x7F,0x49,0x49,0x49,0x41}, {0x7F,0x09,0x09,0x09,0x01},
    {0x3E,0x41,0x49,0x49,0x7A}, {0x7F,0x08,0x08,0x08,0x7F}, {0x00,0x41,0x7F,0x41,0x00},
    {0x20,0x40,0x41,0x3F,0x01}, {0x7F,0x08,0x14,0x22,0x41}, {0x7F,0x40,0x40,0x40,0x40},
    {0x7F,0x02,0x0C,0x02,0x7F}, {0x7F,0x04,0x08,0x10,0x7F}, {0x3E,0x41,0x41,0x41,0x3E},
    {0x7F,0x09,0x09,0x09,0x06}, {0x3E,0x41,0x51,0x21,0x5E}, {0x7F,0x09,0x19,0x29,0x46},
    {0x26,0x49,0x49,0x49,0x32}, {0x01,0x01,0x7F,0x01,0x01}, {0x3F,0x40,0x40,0x40,0x3F},
    {0x1F,0x20,0x40,0x20,0x1F}, {0x3F,0x40,0x38,0x40,0x3F}, {0x63,0x14,0x08,0x14,0x63},
    {0x07,0x08,0x70,0x08,0x07}, {0x61,0x51,0x49,0x45,0x43}
};
const char FONT_SYM_CHARS[] = ".+-%$:\x01\x02\x03";
const uint8_t FONT_SYM[9][5] PROGMEM = {
    {0x00,0x60,0x60,0x00,0x00},   // .
    {0x08,0x08,0x3E,0x08,0x08},   // +
    {0x08,0x08,0x08,0x08,0x08},   // -
    {0x23,0x13,0x08,0x64,0x62},   // %
    {0x24,0x2A,0x7F,0x2A,0x12},   // $
    {0x00,0x36,0x36,0x00,0x00},   // :
    {0x60,0x78,0x7E,0x78,0x60},   // up triangle
    {0x06,0x1E,0x7E,0x1E,0x06},   // down triangle
    {0x08,0x1C,0x3E,0x1C,0x08},   // diamond separator
};

// ---------------------------------------------------------------------------
// Ticker tape state
// ---------------------------------------------------------------------------
uint8_t tapeBits[TAPE_COLS];     // what should be on screen
uint8_t tapeColor[TAPE_COLS];
uint8_t drawnBits[TAPE_COLS];    // what is on screen
uint8_t drawnColor[TAPE_COLS];
bool    tapeFullRedraw = true;
uint16_t lineBuf[TAPE_COLS * DOT_PITCH];

char    tapeText[32];
uint8_t tapeTextColor[32];
uint8_t tapeLen = 0, tapePos = 0, tapeSub = 0, tapeStock = 0;

// ---------------------------------------------------------------------------
// Chart / misc state
// ---------------------------------------------------------------------------
int16_t chartLo = -100, chartHi = 100;   // visible range in basis points
int8_t  featArrowDir = 0;                // +1 up, -1 down, 0 = needs redraw
int8_t  rowArrowDir[NUM_STOCKS];

unsigned long lastTapeMs, lastFlipMs, lastTickMs, lastFeatureMs, lastBlinkMs;
unsigned long nextTickGap = 250;
bool blinkOn = true;

unsigned long clockStartSecOfDay = 0;
unsigned long clockStartMillis = 0;

// ===========================================================================
// Setup / loop
// ===========================================================================
void setup() {
    Serial.begin(9600);
    randomSeed(analogRead(A15) ^ micros());

    uint16_t ID = tft.readID();
    if (ID == 0xD3D3) ID = 0x9486;
    tft.begin(ID);
    tft.setRotation(1);

    parseUploadTime();
    initMarket();

    drawSplash();

    tft.fillScreen(COL_BG);
    drawHeader();
    drawFrames();
    drawBoardStatic();
    initFlaps();
    showFeatured();
    drawClock();

    unsigned long now = millis();
    lastTapeMs = lastFlipMs = lastTickMs = lastFeatureMs = lastBlinkMs = now;
}

void loop() {
    unsigned long now = millis();

    // The tape is the most visible motion on screen, so it goes first.
    if (now - lastTapeMs >= TAPE_FRAME_MS) {
        lastTapeMs = now;
        advanceTape();
    }

    if (now - lastFlipMs >= FLIP_FRAME_MS) {
        lastFlipMs = now;
        for (uint8_t i = 0; i < NUM_STOCKS; i++) flapStep(boardFlap[i]);
        flapStep(featSym);
        flapStep(featPrice);
    }

    if (now - lastTickMs >= nextTickGap) {
        lastTickMs = now;
        nextTickGap = random(TICK_MIN_MS, TICK_MAX_MS + 1);
        marketTick();
    }

    if (now - lastFeatureMs >= FEATURE_MS) {
        lastFeatureMs = now;
        drawRowMarker(featured, false);
        featured = (featured + 1) % NUM_STOCKS;
        showFeatured();
    }

    if (now - lastBlinkMs >= BLINK_MS) {
        lastBlinkMs = now;
        blinkOn = !blinkOn;
        tft.fillCircle(LIVE_X, 18, 5, blinkOn ? COL_UP : RGB(0, 90, 30));
        drawClock();
    }
}

// ===========================================================================
// Market simulation
// ===========================================================================
int16_t toBp(const Stock &s, float p) {
    float bp = (p / s.open - 1.0f) * 10000.0f;
    if (bp > 30000) bp = 30000;
    if (bp < -30000) bp = -30000;
    return (int16_t)round(bp);
}

// Moves one stock's price. Returns true if a new candle was started.
bool simulateTick(Stock &s) {
    float r = (random(-1000, 1001) + random(-1000, 1001)) / 2000.0f;  // -1..1, peaked at 0
    if (random(100) < 3) r *= 4.0f;                                   // the odd big print
    float pull = (s.open - s.price) / s.open * 0.03f;                 // drift back toward open
    float p = s.price * (1.0f + r * 0.0018f + s.drift + pull);
    p = round(p * 100.0f) / 100.0f;
    if (p < 1.0f) p = 1.0f;

    s.price = p;
    if (p > s.hi) s.hi = p;
    if (p < s.lo) s.lo = p;

    int16_t bp = toBp(s, p);
    int16_t *c = s.candle[NUM_CANDLES - 1];
    c[C_CLOSE] = bp;
    if (bp > c[C_HIGH]) c[C_HIGH] = bp;
    if (bp < c[C_LOW])  c[C_LOW]  = bp;

    if (++s.ticksInCandle >= TICKS_PER_CANDLE) {
        s.ticksInCandle = 0;
        memmove(s.candle[0], s.candle[1], sizeof(s.candle[0]) * (NUM_CANDLES - 1));
        int16_t *n = s.candle[NUM_CANDLES - 1];
        n[C_OPEN] = n[C_HIGH] = n[C_LOW] = n[C_CLOSE] = bp;
        s.drift = random(-4, 5) * 0.00015f;
        return true;
    }
    return false;
}

void initMarket() {
    for (uint8_t i = 0; i < NUM_STOCKS; i++) {
        Stock &s = stocks[i];
        s.open = s.hi = s.lo = s.price;
        s.drift = 0;
        s.ticksInCandle = 0;
        memset(s.candle, 0, sizeof(s.candle));
        // Pre-run the session so the charts are full from the first frame.
        for (uint16_t t = 0; t < NUM_CANDLES * TICKS_PER_CANDLE; t++) simulateTick(s);
        rowArrowDir[i] = 0;
    }
}

void marketTick() {
    // Bias toward the featured stock so its chart is always moving.
    uint8_t i = (random(100) < 30) ? featured : random(NUM_STOCKS);
    bool newCandle = simulateTick(stocks[i]);
    updateBoardRow(i);
    if (i == featured) updateFeatured(newCandle);
}

float changePct(const Stock &s) {
    return (s.price - s.open) / s.open * 100.0f;
}

// ===========================================================================
// Split-flap tiles
// ===========================================================================
uint8_t tileW(uint8_t size)     { return 6 * size + 1; }
uint8_t tileH(uint8_t size)     { return 9 * size + 2; }
uint8_t tilePitch(uint8_t size) { return tileW(size) + (size >= 3 ? 2 : 1); }

void flapInit(Flap &f, int16_t x, int16_t y, uint8_t size, uint8_t len, uint16_t fg) {
    f.x = x; f.y = y; f.size = size; f.len = len; f.fg = fg; f.frames = 0;
    memset(f.shown, 0x7F, FLAP_MAX);   // nothing valid shown yet -> every tile flips
    f.shown[FLAP_MAX] = 0;
    memset(f.target, ' ', FLAP_MAX);
    f.target[FLAP_MAX] = 0;
}

void flapSet(Flap &f, const char *s) {
    bool changed = false;
    for (uint8_t j = 0; j < f.len; j++) {
        char c = *s ? *s++ : ' ';
        if (f.target[j] != c) { f.target[j] = c; changed = true; }
        if (f.shown[j] != c) changed = true;
    }
    if (changed) f.frames = FLIP_FRAMES;
}

char randomLike(char c) {
    if (c >= '0' && c <= '9') return '0' + random(10);
    if (c >= 'A' && c <= 'Z') return 'A' + random(26);
    return c;
}

void drawTile(const Flap &f, uint8_t j, char ch) {
    int16_t w = tileW(f.size), h = tileH(f.size);
    int16_t tx = f.x + j * tilePitch(f.size);
    int16_t ty = f.y;
    int16_t half = h / 2;

    tft.fillRect(tx, ty, w, half, COL_TILE_TOP);
    tft.fillRect(tx, ty + half, w, h - half, COL_TILE_BOT);
    tft.drawFastHLine(tx + 1, ty, w - 2, COL_TILE_HI);
    if (ch != ' ')
        tft.drawChar(tx + (w - 5 * f.size) / 2, ty + (h - 7 * f.size) / 2, ch, f.fg, f.fg, f.size);
    tft.drawFastHLine(tx, ty + half, w, COL_BG);        // the split between the flaps
    tft.drawPixel(tx, ty, COL_BG);                      // rounded corners
    tft.drawPixel(tx + w - 1, ty, COL_BG);
    tft.drawPixel(tx, ty + h - 1, COL_BG);
    tft.drawPixel(tx + w - 1, ty + h - 1, COL_BG);
}

void flapStep(Flap &f) {
    if (!f.frames) return;
    f.frames--;
    for (uint8_t j = 0; j < f.len; j++) {
        if (f.shown[j] == f.target[j]) continue;
        drawTile(f, j, f.frames ? randomLike(f.target[j]) : f.target[j]);
    }
    if (!f.frames) memcpy(f.shown, f.target, f.len);
}

void initFlaps() {
    char buf[12];
    for (uint8_t i = 0; i < NUM_STOCKS; i++) {
        flapInit(boardFlap[i], BOARD_TILE_X, rowY(i), 2, 7, COL_CREAM);
        dtostrf(stocks[i].price, 7, 2, buf);
        flapSet(boardFlap[i], buf);
        drawRowChange(i);
    }
    flapInit(featSym, FEAT_X, FEAT_SYM_Y, 3, 5, COL_AMBER);
    flapInit(featPrice, FEAT_X, FEAT_PRICE_Y, 4, 7, COL_CREAM);
}

// ===========================================================================
// Header, frames, splash
// ===========================================================================
void printCentered(const char *s, int16_t y) {
    int16_t x1, y1;
    uint16_t w, h;
    tft.getTextBounds(s, 0, y, &x1, &y1, &w, &h);
    tft.setCursor((SCREEN_W - (int16_t)w) / 2 - x1, y);
    tft.print(s);
}

void drawSplash() {
    tft.fillScreen(COL_BG);
    tft.drawRect(8, 8, SCREEN_W - 16, tft.height() - 16, COL_GOLD);
    tft.drawRect(12, 12, SCREEN_W - 24, tft.height() - 24, COL_GOLD_DIM);

    tft.setFont(&FreeSerifBold18pt7b);
    tft.setTextColor(COL_GOLD);
    printCentered("Wall Street", 130);
    tft.setFont();

    tft.drawFastHLine(140, 146, 200, COL_GOLD_DIM);
    tft.drawFastHLine(140, 149, 200, COL_GOLD_DIM);

    tft.setTextSize(2);
    tft.setTextColor(COL_CREAM);
    printCentered("MARKET TICKER", 162);
    tft.setTextSize(1);
    tft.setTextColor(COL_GOLD_DIM);
    printCentered("- EST. 1792 -", 186);

    // Ring the opening bell
    tft.setTextSize(2);
    for (uint8_t k = 0; k < 3; k++) {
        tft.setTextColor(COL_AMBER);
        printCentered("OPENING BELL", 230);
        delay(350);
        tft.fillRect(100, 228, 280, 20, COL_BG);
        delay(150);
    }
}

void drawHeader() {
    tft.fillRect(0, 0, SCREEN_W, HEADER_H, COL_HEADER);

    tft.setFont(&FreeSerifBold12pt7b);
    tft.setTextColor(COL_GOLD);
    tft.setCursor(10, 26);
    tft.print("Wall Street");
    int16_t titleEnd = tft.getCursorX();
    tft.setFont();

    tft.setTextSize(1);
    tft.setTextColor(COL_CREAM);
    tft.setCursor(titleEnd + 12, 9);
    tft.print("MARKET TICKER");
    tft.setTextColor(COL_GOLD);
    tft.setCursor(titleEnd + 12, 21);
    tft.print("EST. 1792");

    tft.setTextSize(2);
    tft.setTextColor(COL_CREAM);
    tft.setCursor(LIVE_X + 10, 11);
    tft.print("LIVE");

    tft.drawFastHLine(0, HEADER_H + 1, SCREEN_W, COL_GOLD);
    tft.drawFastHLine(0, HEADER_H + 3, SCREEN_W, COL_GOLD);
}

void drawFrames() {
    tft.drawFastVLine(DIVIDER_X, MID_TOP, MID_BOTTOM - MID_TOP, COL_GOLD_DIM);

    tft.drawRect(CHART_X, CHART_Y, CHART_W, CHART_H, COL_GOLD_DIM);

    tft.drawFastHLine(0, TAPE_RULE_Y, SCREEN_W, COL_GOLD);
    tft.drawFastHLine(0, TAPE_RULE_Y + 2, SCREEN_W, COL_GOLD);
    tft.drawFastHLine(0, TAPE_BOTTOM_RULE_Y, SCREEN_W, COL_GOLD);
    tft.drawFastHLine(0, TAPE_BOTTOM_RULE_Y + 2, SCREEN_W, COL_GOLD);
}

void parseUploadTime() {
    int h = (__TIME__[0] - '0') * 10 + (__TIME__[1] - '0');
    int m = (__TIME__[3] - '0') * 10 + (__TIME__[4] - '0');
    int s = (__TIME__[6] - '0') * 10 + (__TIME__[7] - '0');
    clockStartSecOfDay = (unsigned long)h * 3600UL + (unsigned long)m * 60UL + s;
    clockStartMillis = millis();
}

void drawClock() {
    unsigned long elapsed = (millis() - clockStartMillis) / 1000UL;
    unsigned long sec = (clockStartSecOfDay + elapsed) % 86400UL;

    char buf[9];
    snprintf(buf, sizeof(buf), "%02d:%02d:%02d",
             (int)(sec / 3600UL), (int)((sec % 3600UL) / 60UL), (int)(sec % 60UL));

    tft.setTextSize(2);
    tft.setTextColor(COL_AMBER, COL_HEADER);
    tft.setCursor(CLOCK_X, 11);
    tft.print(buf);
}

// ===========================================================================
// Quote board (right side)
// ===========================================================================
int16_t rowY(uint8_t i) { return ROW_Y0 + i * ROW_H; }

void drawBoardStatic() {
    tft.setTextSize(1);
    tft.setTextColor(COL_GOLD);
    tft.setCursor(BOARD_SYM_X, 45);  tft.print("SYMBOL");
    tft.setCursor(BOARD_TILE_X, 45); tft.print("LAST");
    tft.setCursor(BOARD_CHG_X, 45);  tft.print("CHG");

    tft.setTextSize(2);
    tft.setTextColor(COL_AMBER);
    for (uint8_t i = 0; i < NUM_STOCKS; i++) {
        tft.setCursor(BOARD_SYM_X, rowY(i) + 3);
        tft.print(stocks[i].sym);
    }
}

void drawRowMarker(uint8_t i, bool on) {
    tft.fillRect(BOARD_X, rowY(i), 4, tileH(2), on ? COL_GOLD : COL_BG);
}

void drawRowChange(uint8_t i) {
    const Stock &s = stocks[i];
    float pct = changePct(s);
    bool up = pct >= 0;
    uint16_t col = up ? COL_UP : COL_DOWN;
    int16_t cy = rowY(i) + tileH(2) / 2;

    int8_t dir = up ? 1 : -1;
    if (dir != rowArrowDir[i]) {
        rowArrowDir[i] = dir;
        int16_t x = BOARD_CHG_X;
        tft.fillRect(x, cy - 5, 10, 10, COL_BG);
        if (up) tft.fillTriangle(x + 4, cy - 4, x, cy + 3, x + 8, cy + 3, col);
        else    tft.fillTriangle(x, cy - 4, x + 8, cy - 4, x + 4, cy + 3, col);
    }

    char buf[8];
    float a = fabs(pct);
    dtostrf(a, 4, a >= 10 ? 1 : 2, buf);
    strcat(buf, "%");
    tft.setTextSize(1);
    tft.setTextColor(col, COL_BG);
    tft.setCursor(BOARD_CHG_X + 12, cy - 3);
    tft.print(buf);
}

void updateBoardRow(uint8_t i) {
    char buf[12];
    dtostrf(stocks[i].price, 7, 2, buf);
    flapSet(boardFlap[i], buf);
    drawRowChange(i);
}

// ===========================================================================
// Featured stock panel (left side)
// ===========================================================================
void printPadded(const char *s, uint8_t width) {
    uint8_t n = 0;
    while (s[n] && n < width) tft.print(s[n++]);
    while (n++ < width) tft.print(' ');
}

void showFeatured() {
    const Stock &s = stocks[featured];
    drawRowMarker(featured, true);

    flapSet(featSym, s.sym);

    tft.setTextSize(2);
    tft.setTextColor(COL_CREAM, COL_BG);
    tft.setCursor(FEAT_INFO_X, 46);
    printPadded(s.name, 11);

    featArrowDir = 0;
    updateFeatured(true);
}

void drawFeaturedChange() {
    const Stock &s = stocks[featured];
    float ch = s.price - s.open;
    bool up = ch >= 0;
    uint16_t col = up ? COL_UP : COL_DOWN;

    char a[12], b[12], line[28];
    dtostrf(fabs(ch), 1, 2, a);
    dtostrf(fabs(changePct(s)), 1, 2, b);
    snprintf(line, sizeof(line), "%c%s  %c%s%%", up ? '+' : '-', a, up ? '+' : '-', b);
    tft.setTextSize(2);
    tft.setTextColor(col, COL_BG);
    tft.setCursor(FEAT_X, FEAT_CHG_Y);
    printPadded(line, 18);

    int8_t dir = up ? 1 : -1;
    if (dir != featArrowDir) {
        featArrowDir = dir;
        tft.fillRect(ARROW_X, ARROW_Y, ARROW_W + 1, ARROW_H + 1, COL_BG);
        int16_t mid = ARROW_X + ARROW_W / 2;
        if (up) tft.fillTriangle(mid, ARROW_Y, ARROW_X, ARROW_Y + ARROW_H, ARROW_X + ARROW_W, ARROW_Y + ARROW_H, col);
        else    tft.fillTriangle(ARROW_X, ARROW_Y, ARROW_X + ARROW_W, ARROW_Y, mid, ARROW_Y + ARROW_H, col);
    }
}

void drawFeaturedRange() {
    const Stock &s = stocks[featured];
    char h[12], l[12], line[32];
    dtostrf(s.hi, 1, 2, h);
    dtostrf(s.lo, 1, 2, l);
    snprintf(line, sizeof(line), "H %s  L %s", h, l);
    tft.setTextSize(1);
    tft.setTextColor(COL_CREAM_DIM, COL_BG);
    tft.setCursor(FEAT_INFO_X, 64);
    printPadded(line, 22);
}

void updateFeatured(bool fullChart) {
    const Stock &s = stocks[featured];
    char buf[12];
    dtostrf(s.price, 7, 2, buf);
    flapSet(featPrice, buf);
    drawFeaturedChange();
    drawFeaturedRange();

    const int16_t *c = s.candle[NUM_CANDLES - 1];
    if (fullChart || c[C_HIGH] > chartHi || c[C_LOW] < chartLo) {
        drawChartFull();
    } else {
        drawChartSlot(NUM_CANDLES - 1);
        drawPricePointer();
    }
}

// ===========================================================================
// Candlestick chart
// ===========================================================================
int16_t bpToY(int16_t bp) {
    int32_t span = (int32_t)chartHi - chartLo;
    return PLOT_BOTTOM - (int16_t)(((int32_t)bp - chartLo) * (PLOT_BOTTOM - PLOT_TOP) / span);
}

void computeChartScale() {
    const Stock &s = stocks[featured];
    int16_t lo = 0, hi = 0;   // always keep the day-open reference line in view
    for (uint8_t k = 0; k < NUM_CANDLES; k++) {
        if (s.candle[k][C_LOW] < lo)  lo = s.candle[k][C_LOW];
        if (s.candle[k][C_HIGH] > hi) hi = s.candle[k][C_HIGH];
    }
    int16_t pad = (hi - lo) / 8 + 5;
    chartLo = lo - pad;
    chartHi = hi + pad;
}

// Graph-paper background for one vertical strip of the chart.
void drawChartBg(int16_t x, int16_t w) {
    tft.fillRect(x, CHART_Y + 1, w, CHART_H - 2, COL_CHART_BG);
    for (uint8_t g = 1; g < 4; g++)
        tft.drawFastHLine(x, CHART_Y + g * CHART_H / 4, w, COL_GRID);
    int16_t yRef = bpToY(0);                                 // dashed day-open line
    for (int16_t px = x; px < x + w; px++)
        if ((px & 7) < 4) tft.drawPixel(px, yRef, COL_GOLD_DIM);
}

void drawChartSlot(uint8_t k) {
    const int16_t *c = stocks[featured].candle[k];
    int16_t sx = PLOT_X + k * SLOT_W;

    drawChartBg(sx, SLOT_W);
    if (k % 6 == 0) tft.drawFastVLine(sx, CHART_Y + 1, CHART_H - 2, COL_GRID);

    bool up = c[C_CLOSE] >= c[C_OPEN];
    uint16_t col = up ? COL_UP : COL_DOWN;
    int16_t yH = bpToY(c[C_HIGH]);
    int16_t yL = bpToY(c[C_LOW]);
    int16_t yO = bpToY(c[C_OPEN]);
    int16_t yC = bpToY(c[C_CLOSE]);
    int16_t top = min(yO, yC);
    int16_t h = max(abs(yO - yC), 2);

    tft.fillRect(sx + 4, yH, 2, yL - yH + 1, col);   // wick
    tft.fillRect(sx + 2, top, 6, h, col);             // body
}

void drawPricePointer() {
    drawChartBg(PTR_X, CHART_X + CHART_W - 1 - PTR_X);
    int16_t y = bpToY(stocks[featured].candle[NUM_CANDLES - 1][C_CLOSE]);
    tft.fillTriangle(PTR_X + 1, y, PTR_X + 8, y - 4, PTR_X + 8, y + 4, COL_AMBER);
}

void drawChartFull() {
    computeChartScale();
    drawChartBg(CHART_X + 1, PLOT_X - CHART_X - 1);
    for (uint8_t k = 0; k < NUM_CANDLES; k++) drawChartSlot(k);
    drawPricePointer();
}

// ===========================================================================
// LED dot-matrix ticker tape
// ===========================================================================
uint8_t glyphColumn(char ch, uint8_t col) {
    if (ch >= '0' && ch <= '9') return pgm_read_byte(&FONT_DIGITS[ch - '0'][col]);
    if (ch >= 'A' && ch <= 'Z') return pgm_read_byte(&FONT_ALPHA[ch - 'A'][col]);
    if (ch) {
        const char *p = strchr(FONT_SYM_CHARS, ch);
        if (p) return pgm_read_byte(&FONT_SYM[p - FONT_SYM_CHARS][col]);
    }
    return 0;
}

void tapeAppend(const char *s, uint8_t color) {
    while (*s && tapeLen < sizeof(tapeText)) {
        tapeText[tapeLen] = *s++;
        tapeTextColor[tapeLen] = color;
        tapeLen++;
    }
}

// Builds the next "AAPL 238.15 ^1.25  <>  " chunk from live prices.
void buildTapeSegment() {
    const Stock &s = stocks[tapeStock];
    tapeStock = (tapeStock + 1) % NUM_STOCKS;
    tapeLen = 0;

    float ch = s.price - s.open;
    bool up = ch >= 0;
    uint8_t chCol = up ? DOT_GREEN : DOT_RED;
    char num[12];
    char arrow[2] = { up ? CH_UP : CH_DOWN, 0 };

    tapeAppend(s.sym, DOT_AMBER);
    tapeAppend(" ", DOT_OFF);
    dtostrf(s.price, 1, 2, num);
    tapeAppend(num, DOT_CREAM);
    tapeAppend(" ", DOT_OFF);
    tapeAppend(arrow, chCol);
    dtostrf(fabs(ch), 1, 2, num);
    tapeAppend(num, chCol);
    tapeAppend("  ", DOT_OFF);
    char sep[2] = { CH_DIAMOND, 0 };
    tapeAppend(sep, DOT_GOLD);
    tapeAppend("  ", DOT_OFF);
}

// Which glyph columns to show: most are 5 wide, punctuation and spaces are narrower.
void glyphSpan(char ch, uint8_t &first, uint8_t &width) {
    first = 0;
    width = 5;
    if (ch == '.' || ch == ':') { first = 1; width = 2; }
    else if (ch == ' ')         { width = 3; }
}

uint8_t nextTapeColumn(uint8_t &color) {
    if (tapePos >= tapeLen) {
        buildTapeSegment();
        tapePos = 0;
        tapeSub = 0;
    }
    char ch = tapeText[tapePos];
    color = tapeTextColor[tapePos];
    uint8_t first, width;
    glyphSpan(ch, first, width);
    uint8_t bits = tapeSub < width ? glyphColumn(ch, first + tapeSub) : 0;   // then 1 blank column
    if (++tapeSub > width) { tapeSub = 0; tapePos++; }
    return bits;
}

inline uint8_t dotState(uint8_t bits, uint8_t color, uint8_t r) {
    return ((bits >> r) & 1) ? color : DOT_OFF;
}

inline bool dotChanged(uint8_t c, uint8_t r) {
    return tapeFullRedraw ||
           dotState(tapeBits[c], tapeColor[c], r) != dotState(drawnBits[c], drawnColor[c], r);
}

// Pushes one horizontal run of LEDs (one dot row tall) straight to the panel.
void drawDotRun(uint8_t r, uint8_t c0, uint8_t c1) {
    int16_t y = TAPE_Y + r * DOT_PITCH;
    int16_t n = (c1 - c0) * DOT_PITCH;
    tft.setAddrWindow(c0 * DOT_PITCH, y, c1 * DOT_PITCH - 1, y + DOT_SIZE - 1);

    for (uint8_t sub = 0; sub < DOT_SIZE; sub++) {
        bool edge = (sub == 0 || sub == DOT_SIZE - 1);   // rounded LED: corners are dark
        uint16_t *p = lineBuf;
        for (uint8_t c = c0; c < c1; c++) {
            uint8_t s = dotState(tapeBits[c], tapeColor[c], r);
            uint16_t core = DOT_CORE[s], halo = DOT_HALO[s];
            if (edge) { *p++ = COL_BG; *p++ = halo; *p++ = halo; *p++ = COL_BG; }
            else      { *p++ = halo;   *p++ = core; *p++ = core; *p++ = halo;   }
            *p++ = COL_BG;
        }
        tft.pushColors(lineBuf, n, sub == 0);
    }
}

void renderTape() {
    for (uint8_t r = 0; r < TAPE_ROWS; r++) {
        uint8_t c = 0;
        while (c < TAPE_COLS) {
            if (!dotChanged(c, r)) { c++; continue; }
            // Grow the run, bridging short gaps of unchanged dots to save window setups.
            uint8_t start = c, end = c + 1, gap = 0;
            for (uint8_t k = c + 1; k < TAPE_COLS; k++) {
                if (dotChanged(k, r)) { end = k + 1; gap = 0; }
                else if (++gap > 2) break;
            }
            drawDotRun(r, start, end);
            c = end;
        }
    }
    memcpy(drawnBits, tapeBits, TAPE_COLS);
    memcpy(drawnColor, tapeColor, TAPE_COLS);
    tapeFullRedraw = false;
}

void advanceTape() {
    memmove(tapeBits, tapeBits + 1, TAPE_COLS - 1);
    memmove(tapeColor, tapeColor + 1, TAPE_COLS - 1);
    uint8_t color;
    tapeBits[TAPE_COLS - 1] = nextTapeColumn(color);
    tapeColor[TAPE_COLS - 1] = color;
    renderTape();
}
