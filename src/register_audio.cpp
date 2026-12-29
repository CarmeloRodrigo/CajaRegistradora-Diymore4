#include "register_audio.h"
#include "catalog_media.h"
#include "audio_tracks.h"
#include "board.h"
#include <cstring>
#include <SD.h>
#include <SPI.h>

extern const uint8_t tracksStart[] asm("_binary_audio_tracks_bin_start");
extern const uint8_t tracksEnd[] asm("_binary_audio_tracks_bin_end");

namespace {
constexpr size_t SamplesPerBuffer = 1024;
constexpr size_t SdReadSize = 4096;
constexpr size_t DmaBuffers = 8;
constexpr uint32_t SdSampleRate = 32000;
constexpr char ArchivePath[] = "/caja32.pcm";
SPIClass sdSpi(HSPI);

struct SdTrack {
    uint16_t number, reserved;
    uint32_t offset, samples;
};
static_assert(sizeof(SdTrack) == 12);
SdTrack sdTracks[sizeof(AudioTracks) / sizeof(AudioTracks[0])];

bool openAudioCard() {
    pinMode(Board::SdCs, OUTPUT);
    digitalWrite(Board::SdCs, HIGH);
    sdSpi.begin(Board::SdClock, Board::SdMiso, Board::SdMosi, Board::SdCs);
    if (!SD.begin(Board::SdCs, sdSpi, 20000000)) return false;
    File file = SD.open(ArchivePath, FILE_READ);
    char magic[8];
    uint32_t rate = 0, count = 0;
    if (!file || file.read(reinterpret_cast<uint8_t *>(magic), sizeof(magic)) != sizeof(magic) ||
        memcmp(magic, "CAJA32P1", 8) != 0 ||
        file.read(reinterpret_cast<uint8_t *>(&rate), sizeof(rate)) != sizeof(rate) ||
        file.read(reinterpret_cast<uint8_t *>(&count), sizeof(count)) != sizeof(count) ||
        rate != SdSampleRate || count != sizeof(sdTracks) / sizeof(sdTracks[0]) ||
        file.read(reinterpret_cast<uint8_t *>(sdTracks), sizeof(sdTracks)) != sizeof(sdTracks)) {
        return false;
    }
    uint64_t end = 16 + sizeof(sdTracks);
    for (size_t i = 0; i < count; ++i) {
        const auto &track = sdTracks[i];
        if (track.number != AudioTracks[i].number || track.reserved || !track.samples ||
            track.offset != end) return false;
        end += track.samples;
        if (end > file.size()) return false;
    }
    return end == file.size();
}

const SdTrack *findSdTrack(uint16_t number) {
    for (const auto &track : sdTracks) {
        if (track.number == number) return &track;
    }
    return nullptr;
}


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

bool RegisterAudio::configureDac(uint32_t rate) {
    if (channel && configuredRate == rate) return true;
    if (channel) {
        if (dac_continuous_del_channels(channel) != ESP_OK) return false;
        channel = nullptr;
    }
    dac_continuous_config_t config = {};
    config.chan_mask = DAC_CHANNEL_MASK_CH1;
    config.desc_num = DmaBuffers;
    config.buf_size = SamplesPerBuffer * 2;
    config.freq_hz = rate;
    config.clk_src = rate >= 20000 ? DAC_DIGI_CLK_SRC_DEFAULT : DAC_DIGI_CLK_SRC_APLL;
    config.chan_mode = DAC_CHANNEL_MODE_SIMUL;
    esp_err_t result = dac_continuous_new_channels(&config, &channel);
    if (result != ESP_OK) {
        Serial.printf("Audio DAC: %s\n", esp_err_to_name(result));
        channel = nullptr;
        return false;
    }
    configuredRate = rate;
    return true;
}

bool RegisterAudio::begin() {
    pinMode(Board::AudioEnable, OUTPUT);
    digitalWrite(Board::AudioEnable, HIGH);
    sdReady = openAudioCard();
    Serial.println(sdReady ? "Audio microSD: PCM 32000 Hz listo" : "Audio microSD: no disponible, usando memoria interna");
    if (!configureDac(sdReady ? SdSampleRate : AudioSampleRate)) return false;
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

void RegisterAudio::playCustom(uint32_t sound) {
    if (!commands || !sound) return;
    Command command = {};
    command.count = 1;
    command.sound = sound;
    xQueueOverwrite(commands, &command);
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
    File archive;
    SdTrack custom = {};
    static uint8_t data[SdReadSize];
    int32_t customGain = 256;
    if (command.sound) {
        char path[32];
        catalogSoundPath(command.sound, path);
        archive = SD.open(path, FILE_READ);
        if (!archive || !archive.size() || archive.size() > CatalogSoundLimit) {
            Serial.println("Audio microSD: pista de producto no disponible");
            return;
        }
        custom.samples = archive.size();

        // Normalize catalog clips, including ones already saved on the card.
        int peak = 0;
        uint32_t remaining = custom.samples;
        while (remaining && !interrupted()) {
            const size_t count = min(remaining, static_cast<uint32_t>(sizeof(data)));
            if (archive.read(data, count) != count) return;
            for (size_t i = 0; i < count; ++i) {
                peak = max(peak, abs(static_cast<int>(data[i]) - 128));
            }
            remaining -= count;
        }
        if (interrupted()) return;
        if (peak >= 4) customGain = constrain(112 * 256 / peak, 256, 4 * 256);
        Serial.printf("Audio catalogo: pico=%d ganancia=%ld/256\n", peak, static_cast<long>(customGain));
    } else if (sdReady) {
        archive = SD.open(ArchivePath, FILE_READ);
        if (!archive) sdReady = false;
    }
    bool useSD = command.sound || sdReady;
    uint32_t rate = command.sound ? CatalogSoundRate : useSD ? SdSampleRate : AudioSampleRate;
    if (!configureDac(rate) || dac_continuous_enable(channel) != ESP_OK) return;
    uint8_t pcm[SamplesPerBuffer];
    memset(pcm, 128, sizeof(pcm));
    // Establish the DAC midpoint before enabling the amplifier, reducing start clicks.
    bool ok = writeSamples(pcm, sizeof(pcm)) && writeSamples(pcm, sizeof(pcm));
    if (ok) digitalWrite(Board::AudioEnable, LOW);
    size_t used = 0;
    auto appendSample = [&](int32_t sample) {
        sample = sample * level.load() / 15;
        if (abs(sample) <= 384) sample = 0;
        pcm[used++] = static_cast<uint8_t>(constrain((sample + 32768 + 128) >> 8, 0, 255));
        if (used == sizeof(pcm)) {
            ok = writeSamples(pcm, used);
            used = 0;
        }
    };
    for (size_t i = 0; ok && i < command.count; ++i) {
        if (useSD) {
            const SdTrack *track = command.sound ? &custom : findSdTrack(command.tracks[i]);
            ok = track && archive.seek(track->offset);
            if (ok) {
                if (command.sound) Serial.println("Audio PCM32: producto personalizado");
                else Serial.printf("Audio PCM32 pista=%u\n", track->number);
                uint32_t remaining = track->samples;
                uint32_t position = 0;
                uint32_t slowestRead = 0;
                const uint32_t fadeSamples = rate / 100;
                while (remaining && ok && !interrupted()) {
                    size_t count = min(remaining, static_cast<uint32_t>(sizeof(data)));
                    uint32_t readStarted = micros();
                    if (archive.read(data, count) != count) {
                        ok = false;
                        break;
                    }
                    slowestRead = max(slowestRead, micros() - readStarted);
                    remaining -= count;
                    for (size_t n = 0; n < count && ok; ++n, ++position) {
                        int32_t sample = (static_cast<int>(data[n]) - 128) * customGain;
                        uint32_t fade = min(fadeSamples, min(position, track->samples - 1 - position));
                        appendSample(sample * static_cast<int32_t>(fade) / static_cast<int32_t>(fadeSamples));
                    }
                }
                if (slowestRead > 30000) Serial.printf("Audio microSD lectura maxima=%lu us\n", static_cast<unsigned long>(slowestRead));
                if (ok && i + 1 < command.count) {
                    for (uint32_t gap = 0; gap < rate / 25 && ok; ++gap) appendSample(0);
                }
            }
            if (!ok && !interrupted()) {
                Serial.println("Audio microSD: error de lectura, usando memoria interna");
                if (!command.sound) sdReady = false;
            }
            continue;
        }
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
            appendSample(decoder.next());
        }
    }
    if (ok) {
        memset(pcm + used, 128, sizeof(pcm) - used);
        ok = writeSamples(pcm, sizeof(pcm));
        memset(pcm, 128, sizeof(pcm));
        if (ok) ok = writeSamples(pcm, sizeof(pcm));
    }
    if (ok) {
        uint32_t started = millis();
        while (!interrupted() && millis() - started < DmaBuffers * SamplesPerBuffer * 1000 / rate + 20) vTaskDelay(pdMS_TO_TICKS(5));
    }
    digitalWrite(Board::AudioEnable, HIGH);
    dac_continuous_disable(channel);
    if (!command.sound && useSD && !sdReady && !interrupted()) {
        archive.close();
        playCommand(command);
    }
}
