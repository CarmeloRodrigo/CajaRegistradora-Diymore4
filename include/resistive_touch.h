#pragma once
#include <Arduino.h>
#include <Arduino_GFX_Library.h>
#include <SPI.h>
#include <Preferences.h>
#include "board.h"

class ResistiveTouch {
public:
    void begin() {
        pinMode(Board::TouchCs, OUTPUT);
        digitalWrite(Board::TouchCs, HIGH);
        pinMode(Board::TouchIrq, INPUT);
    }

    bool load() {
        Preferences prefs;
        if (!prefs.begin("touch", true)) return false;
        bool valid = prefs.getUChar("valid", 0) == 1;
        if (valid) {
            swapped = prefs.getBool("swap", false);
            x0 = prefs.getInt("x0", x0); x1 = prefs.getInt("x1", x1);
            y0 = prefs.getInt("y0", y0); y1 = prefs.getInt("y1", y1);
            // Old calibrations did not store their orientation and used rotation 1.
            if (prefs.getUChar("rotation", 1) != Board::LcdRotation) {
                int temp = x0; x0 = x1; x1 = temp;
                temp = y0; y0 = y1; y1 = temp;
            }
        }
        prefs.end();
        return valid && abs(x1-x0) > 500 && abs(y1-y0) > 500;
    }

    bool read(int &x, int &y) {
        int rawX, rawY;
        if (!raw(rawX, rawY)) return false;
        if (swapped) { int tmp = rawX; rawX = rawY; rawY = tmp; }
        x = constrain(map(rawX, x0, x1, 24, 455), 0L, 479L);
        y = constrain(map(rawY, y0, y1, 24, 295), 0L, 319L);
        return true;
    }

    bool calibrate(Arduino_GFX &screen) {
        const int px[] = {24, 455, 24};
        const int py[] = {24, 24, 295};
        int rx[3], ry[3];
        for (int i=0; i<3; ++i) {
            screen.fillScreen(0xffff);
            screen.setTextColor(0x2ba6);
            screen.setTextSize(2);
            screen.setCursor(75, 120);
            screen.print("Calibracion tactil");
            screen.setCursor(75, 152);
            screen.print("Toca la cruz y suelta");
            screen.drawCircle(px[i], py[i], 11, 0xf800);
            screen.drawLine(px[i]-15, py[i], px[i]+15, py[i], 0xf800);
            screen.drawLine(px[i], py[i]-15, px[i], py[i]+15, 0xf800);
            uint32_t started = millis();
            while (digitalRead(Board::TouchIrq) == LOW) {
                if (millis()-started > 20000) return false;
                delay(10);
            }
            while (!raw(rx[i],ry[i])) {
                if (millis()-started > 20000) return false;
                delay(10);
            }
            delay(100);
            if (!raw(rx[i],ry[i])) return false;
            while (digitalRead(Board::TouchIrq) == LOW) {
                if (millis()-started > 20000) return false;
                delay(10);
            }
        }
        bool newSwap = abs(rx[1]-rx[0]) < abs(ry[1]-ry[0]);
        int newX0 = newSwap ? ry[0] : rx[0];
        int newX1 = newSwap ? ry[1] : rx[1];
        int newY0 = newSwap ? rx[0] : ry[0];
        int newY1 = newSwap ? rx[2] : ry[2];
        if (abs(newX1-newX0) < 500 || abs(newY1-newY0) < 500) return false;
        swapped = newSwap;
        x0 = newX0; x1 = newX1; y0 = newY0; y1 = newY1;
        Preferences prefs;
        if (prefs.begin("touch", false)) {
            prefs.putBool("swap", swapped);
            prefs.putInt("x0", x0); prefs.putInt("x1", x1);
            prefs.putInt("y0", y0); prefs.putInt("y1", y1);
            prefs.putUChar("rotation", Board::LcdRotation);
            prefs.putUChar("valid", 1);
            prefs.end();
        }
        return true;
    }

private:
    // Approximate default, replaced by on-screen calibration.
    bool swapped = true;
    int x0 = Board::LcdRotation == 3 ? 3750 : 360;
    int x1 = Board::LcdRotation == 3 ? 360 : 3750;
    int y0 = Board::LcdRotation == 3 ? 360 : 3700;
    int y1 = Board::LcdRotation == 3 ? 3700 : 360;

    uint16_t axis(uint8_t command) {
        SPI.transfer(command);
        return (SPI.transfer16(0) >> 3) & 0x0fff;
    }

    bool raw(int &x, int &y) {
        if (digitalRead(Board::TouchIrq) != LOW) return false;
        uint32_t sumX=0, sumY=0;
        SPI.beginTransaction(SPISettings(2000000, MSBFIRST, SPI_MODE0));
        digitalWrite(Board::TouchCs, LOW);
        axis(0xd0); axis(0x90); // Discard the first conversion after switching axes.
        for (int i=0; i<5; ++i) {
            sumX += axis(0xd0);
            sumY += axis(0x90);
        }
        digitalWrite(Board::TouchCs, HIGH);
        SPI.endTransaction();
        x = sumX / 5; y = sumY / 5;
        return x > 40 && x < 4050 && y > 40 && y < 4050;
    }
};
