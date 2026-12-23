#pragma once
#include <Arduino.h>
#include <Wire.h>
#include "board.h"

class Keyboard {
public:
    bool begin() {
        ready = false;
        address = Board::KeyboardAddress;
        if (!address && !detectAddress()) return false;
        switch (Board::KeyboardChip) {
            case Board::Expander::Pcf8574:
                ready = writePort(0xff);
                break;
            case Board::Expander::Mcp23008:
                ready = write(0x0a, 0) && write(0x01, 0) && write(0x00, 0xff);
                break;
            case Board::Expander::Mcp23017:
                ready = write(0x14, 0) && write(0x02, 0) && write(0x00, 0xff) && write(0x0c, 0xf0);
                break;
            case Board::Expander::Tca9554:
                ready = write(1, 0) && write(2, 0) && write(3, 0xff);
                break;
        }
        if (ready) Serial.printf("Teclado I2C: direccion 0x%02X\n", address);
        return ready;
    }

    bool isPressed() const {
        return candidateState != 0;
    }

    char poll(uint32_t now) {
        if (!ready || now - lastScan < 10) return 0;
        lastScan = now;
        uint16_t pressed = 0;
        for (uint8_t row = 0; row < 4; ++row) {
            // Only the active row drives low; others are inputs or weak-high on PCF8574.
            if (!setRows(static_cast<uint8_t>(~(1u << row)))) return 0;
            uint8_t pins;
            if (!readInputs(pins)) {
                setRows(0xff);
                return 0;
            }
            for (uint8_t col = 0; col < 4; ++col) {
                if (!(pins & (1u << (col + 4)))) pressed |= 1u << (row * 4 + col);
            }
        }
        setRows(0xff);
        if (pressed != candidateState) {
            candidateState = pressed;
            changedAt = now;
            return 0;
        }
        if (now - changedAt < 25 || pressed == stableState) return 0;
        uint16_t newKeys = pressed & ~stableState;
        stableState = pressed;
        // Physical wiring: EXIO0 scans the 1-3 keys, EXIO2 scans the 7-9 keys.
        // Category buttons share column 4, and TOTAL is wired to column 3.
        const char keys[] = "123C456F789P0 TL";
        char detected = 0;
        for (uint8_t i = 0; i < 16; ++i) {
            if (!(newKeys & (1u << i))) continue;
            Serial.printf("TeclaFisica F%u C%u = %c\n", i / 4 + 1, i % 4 + 1,
                          keys[i] == ' ' ? '-' : keys[i]);
            if (!detected && keys[i] != ' ') detected = keys[i];
        }
        return detected;
    }

private:
    bool ready = false;
    uint8_t address = 0;
    uint16_t candidateState = 0, stableState = 0;
    uint32_t lastScan = 0, changedAt = 0;

    bool detectAddress() {
        for (uint8_t candidate = 0x20; candidate <= 0x27; ++candidate) {
            Wire.beginTransmission(candidate);
            if (Wire.endTransmission() != 0) continue;
            if (address) {
                Serial.println("Teclado I2C: varias direcciones; configurar KeyboardAddress");
                return false;
            }
            address = candidate;
        }
        if (!address) Serial.println("Teclado I2C: no se encontro expansor entre 0x20 y 0x27");
        return address != 0;
    }

    bool setRows(uint8_t inputs) {
        switch (Board::KeyboardChip) {
            case Board::Expander::Pcf8574: return writePort(inputs);
            case Board::Expander::Mcp23008:
            case Board::Expander::Mcp23017: return write(0x00, inputs);
            default: return write(3, inputs);
        }
    }

    bool readInputs(uint8_t &value) {
        switch (Board::KeyboardChip) {
            case Board::Expander::Pcf8574:
                if (Wire.requestFrom(address, uint8_t(1)) != 1) return false;
                value = Wire.read();
                return true;
            case Board::Expander::Mcp23008: return read(0x09, value);
            case Board::Expander::Mcp23017: return read(0x12, value);
            default: return read(0, value);
        }
    }

    bool writePort(uint8_t value) {
        Wire.beginTransmission(address);
        Wire.write(value);
        return Wire.endTransmission() == 0;
    }

    bool write(uint8_t reg, uint8_t value) {
        Wire.beginTransmission(address);
        Wire.write(reg);
        Wire.write(value);
        return Wire.endTransmission() == 0;
    }

    bool read(uint8_t reg, uint8_t &value) {
        Wire.beginTransmission(address);
        Wire.write(reg);
        if (Wire.endTransmission(false) != 0) return false;
        if (Wire.requestFrom(address, uint8_t(1)) != 1) return false;
        value = Wire.read();
        return true;
    }
};
