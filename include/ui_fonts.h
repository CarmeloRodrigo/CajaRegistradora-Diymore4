#pragma once
#include <stdint.h>

struct UiGlyph {
    uint32_t offset;
    uint8_t width, height;
    int8_t xOffset, yOffset;
    uint8_t advance;
};
struct UiFont {
    const uint8_t *bitmap;
    const UiGlyph *glyphs;
    uint8_t capHeight, ascent, descent;
};
extern const UiFont UiFonts[7];
