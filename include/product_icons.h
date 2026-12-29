#pragma once
#include <Arduino.h>

constexpr int IconSize = 144;
struct ProductIcon {
    const uint16_t *rows;
    const uint16_t *runs;

    void decodeRow(int y, uint16_t *pixels) const {
        const uint16_t *run = runs + rows[y];
        for (int x = 0; x < IconSize;) {
            uint16_t count = *run++;
            uint16_t color = *run++;
            for (int end = x + count; x < end; ++x) pixels[x] = color;
        }
    }
};

const ProductIcon *productIcon(uint16_t track);
