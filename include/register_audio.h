#pragma once

#include <Arduino.h>
#include <atomic>
#include <driver/dac_continuous.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>

class RegisterAudio {
public:
    static constexpr size_t MaxSequence = 16;
    bool begin();
    void play(uint16_t track);
    void playCustom(uint32_t sound);
    bool playSequence(const uint16_t *tracks, size_t count);
    void stop();
    void volume(uint8_t level);
    bool isPlaying() const;

private:
    struct Command {
        uint16_t tracks[MaxSequence];
        size_t count;
        uint32_t sound;
    };
    static void workerEntry(void *context);
    void worker();
    bool configureDac(uint32_t rate);
    void playCommand(const Command &command);
    bool writeSamples(const uint8_t *samples, size_t count);
    bool interrupted() const;

    dac_continuous_handle_t channel = nullptr;
    uint32_t configuredRate = 0;
    bool sdReady = false;
    QueueHandle_t commands = nullptr;
    std::atomic<uint8_t> level{8};
    std::atomic<bool> active{false};
};
