#include <Arduino.h>
#include <TFT_eSPI.h>
#include <math.h>

TFT_eSPI tft = TFT_eSPI();

// Palette (RGB565)
#define BG_COLOR 0x0845     // Deep slate
#define PANEL_DIV 0x296A    // Subtle divider
#define VINYL_BASE 0x1082   // Near-black vinyl
#define VINYL_GROOVE 0x2124 // Groove ring
#define VINYL_SHEEN 0x4A69  // Specular highlight
#define LABEL_BG 0xD965     // Warm amber/coral record label
#define LABEL_RING 0xFFE0   // Center accent
#define BRAID_FILL 0x05DF   // Cyan-blue body
#define BRAID_SHADE 0x0396  // Darker belly/rim shading
#define FACE_DARK 0x0821    // Eyes/mouth ink

// Layout (480x320 landscape)
static const int DIV_X = 240;

// Left: Vinyl geometry (kept as-is)
static const int VINYL_CX = 118;
static const int VINYL_CY = 154;
static const int VINYL_R = 88;
static const int LABEL_R = 32;

// Right: Braid zone
static const int BRAID_MIN_X = DIV_X + 12;
static const int BRAID_MAX_X = 472;
static const int BRAID_MIN_Y = 44;
static const int BRAID_MAX_Y = 308;

enum BraidMood
{
    MOOD_HAPPY,
    MOOD_BLINK,
    MOOD_SURPRISED,
    MOOD_GROOVE,
    MOOD_COUNT
};

float vinylAngle = 0.0f;
unsigned long lastVinylMs = 0;
unsigned long lastBraidMs = 0;
unsigned long lastMoodMs = 0;

static const unsigned long VINYL_MS = 85;  // ~12 fps
static const unsigned long BRAID_MS = 100; // ~10 fps
static const unsigned long MOOD_MS = 3400;

float braidPhase = 0.0f;
BraidMood currentMood = MOOD_HAPPY;

// Previous Braid bounding box for edge-strip diff clearing
int prevX0 = 0, prevY0 = 0, prevX1 = 0, prevY1 = 0;
bool hasPrevBraid = false;

// Previous Vinyl rotor state for clean erase-then-draw inside the platter
bool hasPrevVinyl = false;
float prevVinylAngle = 0.0f;

void drawStaticUI()
{
    tft.fillScreen(BG_COLOR);

    // Headers
    tft.setTextColor(TFT_LIGHTGREY, BG_COLOR);
    tft.setTextSize(2);
    tft.setCursor(18, 12);
    tft.print("Music");
    tft.setCursor(DIV_X + 18, 12);
    tft.print("Braid");

    // Center divider
    tft.drawFastVLine(DIV_X, 8, tft.height() - 16, PANEL_DIV);

    // Static 'playing': the fray badge
    int badgeX = 18;
    int badgeY = 258;
    int badgeW = 204;
    int badgeH = 44;
    tft.fillRoundRect(badgeX, badgeY, badgeW, badgeH, 8, 0x114B);
    tft.drawRoundRect(badgeX, badgeY, badgeW, badgeH, 8, LABEL_BG);

    tft.setTextColor(LABEL_RING, 0x114B);
    tft.setTextSize(1);
    tft.setCursor(badgeX + 10, badgeY + 8);
    tft.print("playing:");

    tft.setTextColor(TFT_WHITE, 0x114B);
    tft.setTextSize(2);
    tft.setCursor(badgeX + 10, badgeY + 21);
    tft.print("The fray - How to save a life");

    // Outer vinyl platter & static grooves
    tft.fillCircle(VINYL_CX, VINYL_CY, VINYL_R + 4, PANEL_DIV);
    tft.fillCircle(VINYL_CX, VINYL_CY, VINYL_R, VINYL_BASE);
    for (int r = LABEL_R + 10; r < VINYL_R - 6; r += 10)
    {
        tft.drawCircle(VINYL_CX, VINYL_CY, r, VINYL_GROOVE);
    }
    tft.drawArc(VINYL_CX, VINYL_CY, VINYL_R - 2, VINYL_R - 6, 210, 260, VINYL_SHEEN, VINYL_BASE, false);
}

void drawVinylCueTicks(int lx, int ly, float angle, uint16_t color)
{
    for (int k = 0; k < 4; k++)
    {
        float a = angle + k * (PI * 0.5f);
        int x1 = lx + (int)(cosf(a) * (LABEL_R + 7));
        int y1 = ly + (int)(sinf(a) * (LABEL_R + 7));
        int x2 = lx + (int)(cosf(a) * (VINYL_R - 10));
        int y2 = ly + (int)(sinf(a) * (VINYL_R - 10));
        tft.drawLine(x1, y1, x2, y2, color);
    }
}

void drawVinylRotor(float angle)
{
    tft.setViewport(VINYL_CX - VINYL_R, VINYL_CY - VINYL_R, VINYL_R * 2, VINYL_R * 2);
    int lx = VINYL_R;
    int ly = VINYL_R;

    tft.startWrite();

    // Erase only the previous cue ticks + repair the groove rings they crossed
    if (hasPrevVinyl)
    {
        drawVinylCueTicks(lx, ly, prevVinylAngle, VINYL_BASE);
        for (int r = LABEL_R + 10; r < VINYL_R - 6; r += 10)
        {
            tft.drawCircle(lx, ly, r, VINYL_GROOVE);
        }
    }

    // Draw new cue ticks
    drawVinylCueTicks(lx, ly, angle, VINYL_SHEEN);

    // Label + rotation indicator (already a closed circle, no trailing arcs)
    tft.fillCircle(lx, ly, LABEL_R, LABEL_BG);
    tft.drawCircle(lx, ly, LABEL_R - 5, LABEL_RING);

    int ix = lx + (int)(cosf(angle) * (LABEL_R - 7));
    int iy = ly + (int)(sinf(angle) * (LABEL_R - 7));
    tft.drawLine(lx, ly, ix, iy, TFT_BLACK);
    tft.fillCircle(lx, ly, 5, BG_COLOR);

    tft.endWrite();
    tft.resetViewport();

    prevVinylAngle = angle;
    hasPrevVinyl = true;
}

void drawBraidFace(int cx, int cy, int lookX, int lookY, BraidMood mood)
{
    int eyeY = cy - 8 + lookY;
    int leftEyeX = cx - 18 + lookX;
    int rightEyeX = cx + 18 + lookX;

    switch (mood)
    {
    case MOOD_BLINK:
        tft.fillRoundRect(leftEyeX - 8, eyeY - 2, 16, 4, 2, FACE_DARK);
        tft.fillRoundRect(rightEyeX - 8, eyeY - 2, 16, 4, 2, FACE_DARK);
        tft.drawLine(cx - 10, cy + 14, cx + 10, cy + 14, FACE_DARK);
        break;

    case MOOD_SURPRISED:
        tft.fillCircle(leftEyeX, eyeY, 8, TFT_WHITE);
        tft.fillCircle(rightEyeX, eyeY, 8, TFT_WHITE);
        tft.fillCircle(leftEyeX, eyeY, 4, FACE_DARK);
        tft.fillCircle(rightEyeX, eyeY, 4, FACE_DARK);
        tft.fillCircle(cx + lookX, cy + 16, 7, FACE_DARK);
        break;

    case MOOD_GROOVE:
        tft.drawArc(leftEyeX, eyeY + 3, 8, 5, 180, 360, FACE_DARK, BRAID_FILL, false);
        tft.drawArc(rightEyeX, eyeY + 3, 8, 5, 180, 360, FACE_DARK, BRAID_FILL, false);
        tft.fillRoundRect(cx - 13, cy + 10, 26, 11, 5, FACE_DARK);
        tft.fillRect(cx - 9, cy + 12, 18, 4, TFT_WHITE);
        break;

    case MOOD_HAPPY:
    default:
        tft.fillCircle(leftEyeX, eyeY, 7, FACE_DARK);
        tft.fillCircle(rightEyeX, eyeY, 7, FACE_DARK);
        tft.fillCircle(leftEyeX - 2, eyeY - 2, 2, TFT_WHITE);
        tft.fillCircle(rightEyeX - 2, eyeY - 2, 2, TFT_WHITE);
        tft.drawArc(cx + lookX / 2, cy + 8, 14, 11, 20, 160, FACE_DARK, BRAID_FILL, false);
        break;
    }
}

void drawBraid(float phase, BraidMood mood)
{
    const int N = 12;
    const float baseR = 54.0f;

    float cx = 356.0f + sinf(phase * 0.55f) * 18.0f;
    float cy = 176.0f + cosf(phase * 0.8f) * 12.0f;
    int icx = (int)cx;
    int icy = (int)cy;

    int px[N], py[N];
    int minX = icx, maxX = icx, minY = icy, maxY = icy;

    for (int i = 0; i < N; i++)
    {
        float theta = (TWO_PI * i) / N;
        float r = baseR + sinf(theta * 3.0f + phase) * 6.0f + cosf(theta * 2.0f - phase) * 4.0f;
        px[i] = (int)(cx + cosf(theta) * r);
        py[i] = (int)(cy + sinf(theta) * r);
        if (px[i] < minX)
            minX = px[i];
        if (px[i] > maxX)
            maxX = px[i];
        if (py[i] < minY)
            minY = py[i];
        if (py[i] > maxY)
            maxY = py[i];
    }

    int curX0 = max(BRAID_MIN_X, minX - 3);
    int curY0 = max(BRAID_MIN_Y, minY - 3);
    int curX1 = min(BRAID_MAX_X, maxX + 3);
    int curY1 = min(BRAID_MAX_Y, maxY + 3);

    tft.startWrite();

    if (hasPrevBraid)
    {
        if (curY0 > prevY0)
        {
            tft.fillRect(prevX0, prevY0, prevX1 - prevX0, min(prevY1, curY0) - prevY0, BG_COLOR);
        }
        if (curY1 < prevY1)
        {
            int top = max(prevY0, curY1);
            tft.fillRect(prevX0, top, prevX1 - prevX0, prevY1 - top, BG_COLOR);
        }
        int midTop = max(prevY0, curY0);
        int midBot = min(prevY1, curY1);
        if (midBot > midTop)
        {
            if (curX0 > prevX0)
            {
                tft.fillRect(prevX0, midTop, min(prevX1, curX0) - prevX0, midBot - midTop, BG_COLOR);
            }
            if (curX1 < prevX1)
            {
                int left = max(prevX0, curX1);
                tft.fillRect(left, midTop, prevX1 - left, midBot - midTop, BG_COLOR);
            }
        }
    }

    for (int i = 0; i < N; i++)
    {
        int next = (i + 1) % N;
        uint16_t segCol = (py[i] > icy + 16) ? BRAID_SHADE : BRAID_FILL;
        tft.fillTriangle(icx, icy, px[i], py[i], px[next], py[next], segCol);
    }

    int lookX = (int)(sinf(phase * 0.55f) * 6.0f);
    int lookY = (int)(cosf(phase * 0.8f) * 4.0f);
    drawBraidFace(icx, icy, lookX, lookY, mood);

    tft.endWrite();

    prevX0 = curX0;
    prevY0 = curY0;
    prevX1 = curX1;
    prevY1 = curY1;
    hasPrevBraid = true;
}

void setup()
{
    Serial.begin(115200);
    tft.init();
    tft.setRotation(1);

    drawStaticUI();
    drawVinylRotor(vinylAngle);
    drawBraid(braidPhase, currentMood);
}

void loop()
{
    unsigned long now = millis();

    if (now - lastMoodMs >= MOOD_MS)
    {
        lastMoodMs = now;
        currentMood = static_cast<BraidMood>((currentMood + 1) % MOOD_COUNT);
    }

    if (now - lastVinylMs >= VINYL_MS)
    {
        lastVinylMs = now;
        vinylAngle += 0.11f;
        if (vinylAngle >= TWO_PI)
            vinylAngle -= TWO_PI;
        drawVinylRotor(vinylAngle);
    }

    if (now - lastBraidMs >= BRAID_MS)
    {
        lastBraidMs = now;
        braidPhase += 0.18f;
        drawBraid(braidPhase, currentMood);
    }
}