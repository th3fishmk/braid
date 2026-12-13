#include <Arduino.h>
#include <TFT_eSPI.h>

TFT_eSPI tft = TFT_eSPI();

const unsigned long FRAME_MS = 50; // ~28 fps stress pace
unsigned long lastFrame = 0;
int tick = 0;

struct Ball
{
    int x;
    int y;
    int dx;
    int dy;
    int r;
    uint16_t color;
};

Ball balls[] = {
    {80, 90, 4, 3, 14, TFT_CYAN},
    {200, 140, -5, 4, 18, TFT_YELLOW},
    {150, 210, 3, -4, 12, TFT_MAGENTA},
    {320, 120, -4, -3, 16, TFT_GREEN},
    {260, 240, 5, 2, 10, TFT_ORANGE},
};
const int NUM_BALLS = sizeof(balls) / sizeof(balls[0]);

int prevX[NUM_BALLS];
int prevY[NUM_BALLS];
int prevSweepX = 20;

const int TOP_SAFE_Y = 38; // Keeps header text safe from moving elements

void drawStaticFrame()
{
    tft.fillScreen(TFT_BLACK);
    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    tft.setTextSize(2);
    tft.setCursor(12, 10);
    tft.print("STRESS TEST: MULTI-OBJ");

    // Border box around active test zone
    tft.drawRect(6, TOP_SAFE_Y, tft.width() - 12, tft.height() - TOP_SAFE_Y - 6, TFT_DARKGREY);
}

void setup()
{
    Serial.begin(115200);
    tft.init();
    tft.setRotation(1);
    drawStaticFrame();

    for (int i = 0; i < NUM_BALLS; i++)
    {
        prevX[i] = balls[i].x;
        prevY[i] = balls[i].y;
        tft.fillCircle(balls[i].x, balls[i].y, balls[i].r, balls[i].color);
    }
}

void loop()
{
    unsigned long now = millis();
    if (now - lastFrame < FRAME_MS)
        return;
    lastFrame = now;
    tick++;

    int minX = 10;
    int maxX = tft.width() - 10;
    int minY = TOP_SAFE_Y + 4;
    int maxY = tft.height() - 10;

    // 1. Erase previous vertical sweep line
    tft.drawFastVLine(prevSweepX, minY, maxY - minY, TFT_BLACK);

    // 2. Erase previous ball bounding boxes
    for (int i = 0; i < NUM_BALLS; i++)
    {
        int pad = balls[i].r + 2;
        tft.fillRect(prevX[i] - pad, prevY[i] - pad, pad * 2, pad * 2, TFT_BLACK);
    }

    // 3. Draw new vertical sweep line
    int sweepX = minX + ((tick * 7) % (maxX - minX));
    tft.drawFastVLine(sweepX, minY, maxY - minY, TFT_NAVY);
    prevSweepX = sweepX;

    // 4. Update and draw animated equalizer bars along bottom edge
    int barCount = 12;
    int barW = 24;
    int gap = 6;
    int baseY = maxY - 4;
    for (int b = 0; b < barCount; b++)
    {
        int bx = minX + 8 + b * (barW + gap);
        int h = 8 + ((tick * 3 + b * 5) % 28);
        tft.fillRect(bx, baseY - 36, barW, 36, TFT_BLACK);
        tft.fillRect(bx, baseY - h, barW, h, (b % 2 == 0) ? TFT_CYAN : TFT_YELLOW);
    }

    // 5. Update and draw bouncing balls
    for (int i = 0; i < NUM_BALLS; i++)
    {
        balls[i].x += balls[i].dx;
        balls[i].y += balls[i].dy;

        int bMinX = minX + balls[i].r;
        int bMaxX = maxX - balls[i].r;
        int bMinY = minY + balls[i].r;
        int bMaxY = maxY - 42 - balls[i].r;

        if (balls[i].x <= bMinX || balls[i].x >= bMaxX)
        {
            balls[i].dx = -balls[i].dx;
            balls[i].x = constrain(balls[i].x, bMinX, bMaxX);
        }
        if (balls[i].y <= bMinY || balls[i].y >= bMaxY)
        {
            balls[i].dy = -balls[i].dy;
            balls[i].y = constrain(balls[i].y, bMinY, bMaxY);
        }

        tft.fillCircle(balls[i].x, balls[i].y, balls[i].r, balls[i].color);
        prevX[i] = balls[i].x;
        prevY[i] = balls[i].y;
    }

    // 6. Update live frame counter in top-right corner
    tft.fillRect(tft.width() - 130, 8, 120, 22, TFT_BLACK);
    tft.setTextColor(TFT_GREEN, TFT_BLACK);
    tft.setTextSize(2);
    tft.setCursor(tft.width() - 126, 10);
    tft.print("T:");
    tft.print(tick);
}