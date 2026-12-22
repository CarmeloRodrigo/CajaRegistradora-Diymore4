#include "register_audio.h"
#include "audio_tracks.h"
#include "board.h"
#include <cstring>

extern const uint8_t tracksStart[] asm("_binary_audio_tracks_bin_start");
extern const uint8_t tracksEnd[] asm("_binary_audio_tracks_bin_end");

namespace {
constexpr size_t SamplesPerBuffer = 512;
constexpr size_t DmaBuffers = 8;
constexpr uint32_t DrainTimeMs = DmaBuffers * SamplesPerBuffer * 1000 / AudioSampleRate + 20;

const AudioTrack *findTrack(uint16_t number) {
    for (const auto &track : AudioTracks) {
        if (track.number == number) return &track;
    }
    return nullptr;
}

// IMA ADPCM: each clip begins with its first sample and a zero step index.
class Decoder {
public:
    explicit Decoder(const uint8_t *data) : packed(data + 2) {
        predictor = static_cast<int16_t>(data[0] | (uint16_t(data[1]) << 8));
    }

    int16_t next() {
        if (position == 0) {
            ++position;
            return predictor;
        }
        uint32_t nibble = position++ - 1;
        uint8_t code = (packed[nibble / 2] >> ((nibble % 2) * 4)) & 15;
        int step = AdpcmStepTable[index];
        int difference = step >> 3;
        if (code & 4) difference += step;
        if (code & 2) difference += step >> 1;
        if (code & 1) difference += step >> 2;
        predictor = constrain(predictor + ((code & 8) ? -difference : difference), -32768, 32767);
        index = constrain(index + AdpcmIndexTable[code & 7], 0, 88);
        return predictor;
    }

private:
    const uint8_t *packed;
    uint32_t position = 0;
    int predictor = 0, index = 0;
};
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
    commands = xQueueCreate(1, sizeof(Command));
    if (!commands || xTaskCreatePinnedToCore(workerEntry, "audio", 4096, this, 2, nullptr, 0) != pdPASS) {
        if (commands) vQueueDelete(commands);
        commands = nullptr;
        dac_continuous_del_channels(channel);
        channel = nullptr;
        return false;
    }
    return true;
}

void RegisterAudio::play(uint16_t number) {
    playSequence(&number, 1);
}

bool RegisterAudio::playSequence(const uint16_t *numbers, size_t count) {
    if (!commands || !count || count > MaxSequence) return false;
    Command command = {};
    command.count = count;
    for (size_t i = 0; i < count; ++i) command.tracks[i] = numbers[i];
    return xQueueOverwrite(commands, &command) == pdPASS;
}

void RegisterAudio::stop() {
    if (commands) {
        Command command = {};
        xQueueOverwrite(commands, &command);
    }
}

void RegisterAudio::volume(uint8_t value) {
    level.store(min(value, static_cast<uint8_t>(15)));
}

bool RegisterAudio::isPlaying() const {
    return active.load() || (commands && uxQueueMessagesWaiting(commands));
}

bool RegisterAudio::interrupted() const {
    return uxQueueMessagesWaiting(commands) != 0;
}

void RegisterAudio::workerEntry(void *context) {
    static_cast<RegisterAudio *>(context)->worker();
}

void RegisterAudio::worker() {
    Command command;
    while (true) {
        if (xQueueReceive(commands, &command, portMAX_DELAY) != pdTRUE) continue;
        if (command.count) {
            active.store(true);
            playCommand(command);
            active.store(false);
        }
    }
}

bool RegisterAudio::writeSamples(const uint8_t *samples, size_t count) {
    size_t offset = 0;
    unsigned retries = 0;
    while (offset < count && !interrupted()) {
        size_t loaded = 0;
        esp_err_t result = dac_continuous_write(channel, samples + offset, count - offset, &loaded, 100);
        if (result != ESP_OK && result != ESP_ERR_TIMEOUT) {
            Serial.printf("Audio DAC error: %s\n", esp_err_to_name(result));
            return false;
        }
        if (loaded) {
            offset += loaded;
            retries = 0;
        } else if (++retries >= 3) {
            Serial.println("Audio DAC: tiempo de espera agotado");
            return false;
        }
    }
    return offset == count && !interrupted();
}

void RegisterAudio::playCommand(const Command &command) {
    if (dac_continuous_enable(channel) != ESP_OK) return;
    uint8_t pcm[SamplesPerBuffer];
    memset(pcm, 128, sizeof(pcm));
    // Establish the DAC midpoint before enabling the amplifier, reducing start clicks.
    bool ok = writeSamples(pcm, sizeof(pcm));
    if (ok) digitalWrite(Board::AudioEnable, LOW);
    size_t used = 0;
    for (size_t i = 0; ok && i < command.count; ++i) {
        const AudioTrack *track = findTrack(command.tracks[i]);
        if (!track || !track->samples || track->length != 2 + track->samples / 2 ||
            track->offset + track->length > static_cast<size_t>(tracksEnd - tracksStart)) {
            Serial.printf("Audio: pista %u no encontrada o invalida\n", command.tracks[i]);
            ok = false;
            break;
        }
        Serial.printf("Audio pista=%u\n", track->number);
        Decoder decoder(tracksStart + track->offset);
        for (uint32_t n = 0; n < track->samples && ok; ++n) {
            int32_t sample = static_cast<int32_t>(decoder.next()) * level.load() / 15;
            pcm[used++] = static_cast<uint8_t>((sample + 32768) >> 8);
            if (used == sizeof(pcm)) {
                ok = writeSamples(pcm, used);
                used = 0;
            }
        }
    }
    if (ok) {
        memset(pcm + used, 128, sizeof(pcm) - used);
        ok = writeSamples(pcm, sizeof(pcm));
    }
    if (ok) {
        uint32_t started = millis();
        while (!interrupted() && millis() - started < DrainTimeMs) vTaskDelay(pdMS_TO_TICKS(5));
    }
    digitalWrite(Board::AudioEnable, HIGH);
    dac_continuous_disable(channel);
}
