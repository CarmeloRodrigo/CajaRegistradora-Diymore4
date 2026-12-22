#include "register_audio.h"
#include "audio_tracks.h"
#include "board.h"

extern const uint8_t tracksStart[] asm("_binary_audio_tracks_bin_start");
extern const uint8_t tracksEnd[] asm("_binary_audio_tracks_bin_end");

namespace {
constexpr size_t SamplesPerBuffer = 256;
constexpr size_t DmaBuffers = 6;
constexpr uint32_t DrainTimeMs = DmaBuffers * SamplesPerBuffer * 1000 / AudioSampleRate + 10;

// Convert a G.711 mu-law byte to a signed 16-bit PCM sample.
int16_t decodeSample(uint8_t encoded) {
    uint8_t value = ~encoded;
    int sample = ((value & 0x0f) << 3) + 0x84;
    sample <<= (value >> 4) & 7;
    return (value & 0x80) ? 0x84 - sample : sample - 0x84;
}
}

bool RegisterAudio::begin() {
    pinMode(Board::AudioEnable, OUTPUT);
    digitalWrite(Board::AudioEnable, HIGH);
    dac_continuous_config_t config = {};
    config.chan_mask = DAC_CHANNEL_MASK_CH1; // GPIO26
    config.desc_num = DmaBuffers;
    config.buf_size = SamplesPerBuffer * 2; // The ESP32 DAC uses 16-bit DMA slots.
    config.freq_hz = AudioSampleRate;
    config.clk_src = DAC_DIGI_CLK_SRC_APLL;
    config.chan_mode = DAC_CHANNEL_MODE_SIMUL;
    esp_err_t result = dac_continuous_new_channels(&config, &channel);
    if (result != ESP_OK) {
        Serial.printf("Audio DAC: %s\n", esp_err_to_name(result));
        channel = nullptr;
        return false;
    }
    return true;
}

void RegisterAudio::play(uint16_t number) {
    playSequence(&number, 1);
}

bool RegisterAudio::playSequence(const uint16_t *numbers, size_t count) {
    if (!channel || !count || count > MaxSequence) return false;
    stop();
    for (size_t i = 0; i < count; ++i) sequence[i] = numbers[i];
    sequenceCount = count;
    if (!loadNextTrack() || dac_continuous_enable(channel) != ESP_OK) {
        stop();
        return false;
    }
    active = true;
    poll();
    if (active) digitalWrite(Board::AudioEnable, LOW);
    return active;
}

bool RegisterAudio::loadNextTrack() {
    if (sequenceIndex >= sequenceCount) return false;
    uint16_t number = sequence[sequenceIndex++];
    for (const auto &track : AudioTracks) {
        if (track.number != number) continue;
        if (track.offset + track.length > static_cast<size_t>(tracksEnd - tracksStart)) return false;
        next = tracksStart + track.offset;
        remaining = track.length;
        Serial.printf("Audio pista=%u\n", number);
        return true;
    }
    Serial.printf("Audio: pista %u no encontrada\n", number);
    return false;
}

void RegisterAudio::stop() {
    digitalWrite(Board::AudioEnable, HIGH);
    if (active) dac_continuous_disable(channel);
    active = false;
    remaining = 0;
    drainUntil = 0;
    sequenceCount = sequenceIndex = 0;
}

void RegisterAudio::volume(uint8_t value) {
    level = min(value, static_cast<uint8_t>(15));
}

void RegisterAudio::poll() {
    if (!active) return;
    if (!remaining) {
        if (sequenceIndex < sequenceCount) {
            if (!loadNextTrack()) {
                stop();
                return;
            }
        } else {
            if (static_cast<int32_t>(millis() - drainUntil) >= 0) stop();
            return;
        }
    }

    uint8_t pcm[SamplesPerBuffer];
    size_t count = min(remaining, SamplesPerBuffer);
    for (size_t i = 0; i < count; ++i) {
        int16_t sample = static_cast<int32_t>(decodeSample(next[i])) * level / 15;
        pcm[i] = static_cast<uint8_t>((static_cast<int32_t>(sample) + 32768) >> 8);
    }
    size_t written = 0;
    // Never block the touch, keyboard or animation loop waiting for DMA.
    esp_err_t result = dac_continuous_write(channel, pcm, count, &written, 0);
    if (result != ESP_OK && result != ESP_ERR_TIMEOUT) {
        Serial.printf("Audio DAC error: %s\n", esp_err_to_name(result));
        stop();
        return;
    }
    size_t consumed = written;
    remaining -= consumed;
    next += consumed;
    if (!remaining && sequenceIndex == sequenceCount) drainUntil = millis() + DrainTimeMs;
}
