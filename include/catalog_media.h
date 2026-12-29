#pragma once
#include <Arduino.h>

constexpr uint32_t CatalogSoundRate = 32000;
constexpr uint32_t CatalogSoundLimit = 3 * CatalogSoundRate;

inline void catalogSoundPath(uint32_t sound, char (&path)[32]) {
    snprintf(path, sizeof(path), "/caja-snd/%08lx.pcm", static_cast<unsigned long>(sound));
}
