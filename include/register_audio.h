#pragma once

#include <Arduino.h>
#include <driver/dac_continuous.h>

class RegisterAudio {
public:
    static constexpr size_t MaxSequence = 16;
    bool begin();
    void play(uint16_t track);
    bool playSequence(const uint16_t *tracks, size_t count);
    void stop();
    void volume(uint8_t level);
    void poll();
    bool isPlaying() const { return active; }

private:
    bool loadNextTrack();
    dac_continuous_handle_t channel = nullptr;
    const uint8_t *next = nullptr;
    size_t remaining = 0;
    uint8_t level = 8;
    bool active = false;
    uint32_t drainUntil = 0;
    uint16_t sequence[MaxSequence] = {};
    size_t sequenceCount = 0, sequenceIndex = 0;
};
