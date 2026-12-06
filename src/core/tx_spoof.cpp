/*
- ACME-433 - OOK transmit & temperature sensor spoofing implementation.
- SPDX-License-Identifier: MIT
 */

#include "core/tx_spoof.h"

#include <Arduino.h>
#include <RadioLib.h>
#include <SPI.h>
#include <driver/rmt.h>
#include <math.h>
#include <memory>
#include <new>
#include <stdlib.h>
#include <string.h>

#include "config.h"
#include "core/rf.h"

extern SPIClass newSPI;

namespace acme433::core {
namespace {

enum class TemperatureFormat { Nexus, Rubicson, AuriolAfw, AuriolAhfl };

struct TemperatureEncoder {
    const char* model;
    const char* decoderKey;
    TemperatureFormat format;
};

constexpr TemperatureEncoder kTemperatureEncoders[] = {
    {"Nexus-TH", "nexus", TemperatureFormat::Nexus},
    {"Rubicson-Temperature", "rubicson", TemperatureFormat::Rubicson},
    {"Auriol-AFW2A1", "auriol_afw2a1", TemperatureFormat::AuriolAfw},
    {"Auriol-AHFL", "auriol_ahfl", TemperatureFormat::AuriolAhfl},
};

const TemperatureEncoder* temperatureEncoderFor(const RfDecoded& report) {
    for (const auto& encoder : kTemperatureEncoders) {
        if (strcmp(encoder.model, report.model) == 0) return &encoder;
    }
    return nullptr;
}

uint16_t encodeTempTenths12(float tempC) {
    const float bounded = fminf(204.7f, fmaxf(-204.8f, tempC));
    return static_cast<uint16_t>(lroundf(bounded * 10.0f) & 0x0FFF);
}

uint32_t extractIdValue(const RfDecoded& src) {
    for (uint8_t i = 0; i < src.pairCount; i++) {
        if (strcmp(src.pairs[i].key, "id") == 0) {
            return static_cast<uint32_t>(strtoul(src.pairs[i].val, nullptr, 0));
        }
    }
    return 0x42u;
}

uint8_t extractChannelIndex(const RfDecoded& src) {
    for (uint8_t i = 0; i < src.pairCount; i++) {
        if (strcmp(src.pairs[i].key, "channel") == 0 ||
            strcmp(src.pairs[i].key, "ch") == 0) {
            long ch = strtol(src.pairs[i].val, nullptr, 10);
            if (ch >= 1 && ch <= 4) return static_cast<uint8_t>((ch - 1) & 0x03);
            return static_cast<uint8_t>(ch & 0x03);
        }
    }
    return 0;
}

uint8_t extractBatteryBit(const RfDecoded& src) {
    for (uint8_t i = 0; i < src.pairCount; i++) {
        if (strstr(src.pairs[i].key, "batt") != nullptr) {
            return (strtol(src.pairs[i].val, nullptr, 10) != 0) ? 1u : 0u;
        }
    }
    return 1u;
}

uint8_t extractHumidityValue(const RfDecoded& src, uint8_t maximum = 99) {
    for (uint8_t i = 0; i < src.pairCount; i++) {
        if (strstr(src.pairs[i].key, "humid") != nullptr) {
            long h = strtol(src.pairs[i].val, nullptr, 10);
            if (h < 0) h = 0;
            if (h > maximum) h = maximum;
            return static_cast<uint8_t>(h);
        }
    }
    return 50u;
}

uint8_t extractButtonBit(const RfDecoded& src) {
    for (uint8_t i = 0; i < src.pairCount; i++) {
        if (strcmp(src.pairs[i].key, "button") == 0) {
            return strtol(src.pairs[i].val, nullptr, 10) != 0;
        }
    }
    return 0;
}

// Standard CRC-8 used by Rubicson / TFA 30.3204.10 (poly 0x31, init 0x6C).
uint8_t crc8Rubicson(const uint8_t* data, size_t len) {
    uint8_t crc = 0x6C;
    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (uint8_t b = 0; b < 8; b++) {
            if (crc & 0x80) {
                crc = static_cast<uint8_t>((crc << 1) ^ 0x31);
            } else {
                crc <<= 1;
            }
        }
    }
    return crc;
}

size_t encodePulseDistance(uint64_t frame,
                           uint8_t  bitCount,
                           int32_t  markUs,
                           int32_t  zeroSpaceUs,
                           int32_t  oneSpaceUs,
                           int32_t  syncSpaceUs,
                           uint8_t  repeats,
                           int32_t* outPulsesUs,
                           size_t   maxPulses) {
    if (maxPulses < static_cast<size_t>(repeats) * (bitCount + 1) * 2) return 0;
    size_t idx = 0;
    for (uint8_t rep = 0; rep < repeats; rep++) {
        for (int bit = static_cast<int>(bitCount) - 1; bit >= 0; --bit) {
            bool isOne = ((frame >> bit) & 0x01ULL) != 0;
            outPulsesUs[idx++] = markUs;
            outPulsesUs[idx++] = isOne ? -oneSpaceUs : -zeroSpaceUs;
        }
        outPulsesUs[idx++] = markUs;
        outPulsesUs[idx++] = -syncSpaceUs;
    }
    return idx;
}

constexpr rmt_channel_t kTxChannel = RMT_CHANNEL_0;

TxResult sendRadioPulses(float freqMhz, const rmt_item32_t* items, int itemCount,
                        bool (*cancel)(void*), void* cancelContext) {
    TxResult res{false, "TX init error"};
#if defined(RF_MODULE_CS) && defined(RF_MODULE_GDO0) && defined(RF_MODULE_MISO)
#ifdef NFC_CS_PIN
    pinMode(NFC_CS_PIN, OUTPUT);
    digitalWrite(NFC_CS_PIN, HIGH);
#endif
#ifdef RF_SW0_PIN
    pinMode(RF_SW0_PIN, OUTPUT);
    digitalWrite(RF_SW0_PIN, freqMhz >= 380.0f ? HIGH : LOW);
#endif
    Module radioMod(RF_MODULE_CS, RF_MODULE_GDO0, RADIOLIB_NC, RADIOLIB_NC,
                    newSPI, SPISettings(2000000, MSBFIRST, SPI_MODE0));
    CC1101 cc(&radioMod);

    int16_t radioState = cc.begin(freqMhz, 2.0f, 10.0f, 135.4f, 10, 32);
    if (radioState == RADIOLIB_ERR_NONE) radioState = cc.setOOK(true);
#ifdef CAP_U219
    // On U219, GDO2 controls RF_SW1. Asynchronous TX leaves it mapped.
    const uint8_t gdo2 = RADIOLIB_CC1101_GDOX_HW_TO_0 |
        (freqMhz < 380.0f || freqMhz >= 600.0f ? RADIOLIB_CC1101_GDO2_INV : 0);
    if (radioState == RADIOLIB_ERR_NONE) radioState = cc.setDIOMapping(2, gdo2);
#endif
    if (radioState != RADIOLIB_ERR_NONE) {
        snprintf(res.status, sizeof(res.status), "CC1101 setup err: %d", radioState);
        return res;
    }

    // RMT clocks the OOK waveform at 1 us per tick while the task waits.
    rmt_config_t config{};
    config.rmt_mode = RMT_MODE_TX;
    config.channel = kTxChannel;
    config.gpio_num = static_cast<gpio_num_t>(RF_MODULE_GDO0);
    config.clk_div = 80;
    config.mem_block_num = 1;
    config.tx_config.idle_output_en = true;
    config.tx_config.idle_level = RMT_IDLE_LEVEL_LOW;
    esp_err_t rmtState = rmt_config(&config);
    if (rmtState == ESP_OK) rmtState = rmt_driver_install(kTxChannel, 0, 0);
    if (rmtState != ESP_OK) {
        pinMode(RF_MODULE_GDO0, INPUT);
        snprintf(res.status, sizeof(res.status), "RMT setup err: %d", rmtState);
        return res;
    }

    radioState = cc.transmitDirectAsync();
    if (radioState == RADIOLIB_ERR_NONE) {
        delay(2);  // Let the CC1101 settle before the first pulse.
        rmtState = rmt_write_items(kTxChannel, items, itemCount, !cancel);
        if (cancel && rmtState == ESP_OK) {
            const uint32_t started = millis();
            while ((rmtState = rmt_wait_tx_done(kTxChannel, 0)) == ESP_ERR_TIMEOUT) {
                const bool requested = cancel(cancelContext);
                if (requested || millis() - started > kMaxOokReplayDurationUs / 1000 + 100) {
                    res.cancelled = requested;
                    break;
                }
                vTaskDelay(1);
            }
        }
    }
    const int16_t standbyState = cc.standby();
    if (cancel && rmtState == ESP_ERR_TIMEOUT) {
        const esp_err_t stopState = rmt_tx_stop(kTxChannel);
        if (stopState != ESP_OK) {
            rmtState = stopState;
            res.cancelled = false;
        } else if (res.cancelled) {
            rmtState = ESP_OK;
        }
    }
    const esp_err_t cleanupState = rmt_driver_uninstall(kTxChannel);
    pinMode(RF_MODULE_GDO0, INPUT);

    if (radioState != RADIOLIB_ERR_NONE || standbyState != RADIOLIB_ERR_NONE) {
        res.cancelled = false;
        const int16_t error = radioState != RADIOLIB_ERR_NONE ? radioState : standbyState;
        snprintf(res.status, sizeof(res.status), "CC1101 TX err: %d", error);
    } else if (rmtState != ESP_OK || cleanupState != ESP_OK) {
        res.cancelled = false;
        const esp_err_t error = rmtState != ESP_OK ? rmtState : cleanupState;
        snprintf(res.status, sizeof(res.status), "RMT TX err: %d", error);
    } else if (res.cancelled) {
        snprintf(res.status, sizeof(res.status), "TX CANCELLED");
    } else {
        res.ok = true;
        snprintf(res.status, sizeof(res.status), "TX OK (%.2f MHz)", freqMhz);
    }
#else
    snprintf(res.status, sizeof(res.status), "Missing RF pins");
#endif
    return res;
}

}  // namespace

bool canEditTemperature(const RfDecoded& report) {
    if (!temperatureEncoderFor(report)) return false;
    for (uint8_t i = 0; i < report.pairCount; ++i) {
        if (strcmp(report.pairs[i].key, "temperature_C") == 0) return true;
    }
    return false;
}

const char* temperatureTxModel(const char* decoderKey) {
    if (!decoderKey) return nullptr;
    for (const auto& encoder : kTemperatureEncoders) {
        if (strcmp(encoder.decoderKey, decoderKey) == 0) return encoder.model;
    }
    return nullptr;
}

size_t buildSpoofedSensorPulses(const RfDecoded& src,
                                float          newTempC,
                                int32_t*       outPulsesUs,
                                size_t         maxPulses,
                                uint8_t        repeats) {
    const auto* encoder = temperatureEncoderFor(src);
    if (!encoder || !outPulsesUs || !isfinite(newTempC)) {
        return 0;
    }
    if (!repeats) repeats = encoder->format == TemperatureFormat::AuriolAfw ? 12 : 8;

    uint8_t  idByte = static_cast<uint8_t>(extractIdValue(src) & 0xFF);
    uint8_t  batt = extractBatteryBit(src);
    uint8_t  chIdx = extractChannelIndex(src);
    uint16_t temp12 = encodeTempTenths12(newTempC);
    uint8_t  humByte = extractHumidityValue(src);

    if (encoder->format == TemperatureFormat::AuriolAfw ||
        encoder->format == TemperatureFormat::AuriolAhfl) {
        const uint8_t flags = (batt << 3) | (extractButtonBit(src) << 2) | chIdx;
        const uint32_t header = (static_cast<uint32_t>(idByte) << 16) |
                                (static_cast<uint32_t>(flags) << 12) | temp12;
        if (encoder->format == TemperatureFormat::AuriolAfw) {
            if (newTempC < -51.1f || newTempC > 76.7f) {
                return 0;
            }
            const uint64_t frame = (static_cast<uint64_t>(header) << 12) | 0xA00u |
                                   extractHumidityValue(src, 100);
            return encodePulseDistance(frame, 36, 500, 576, 1536, 3000, repeats,
                                       outPulsesUs, maxPulses);
        }

        const uint64_t payload = (static_cast<uint64_t>(header) << 12) |
                                 (static_cast<uint32_t>(extractHumidityValue(src, 127)) << 5) | 4u;
        uint8_t checksum = 0;
        for (uint64_t nibbles = payload; nibbles != 0; nibbles >>= 4) {
            checksum += nibbles & 0x0F;
        }
        const uint64_t frame = (payload << 6) | (checksum & 0x3Fu);
        return encodePulseDistance(frame, 42, 500, 2100, 4150, 8000, repeats,
                                   outPulsesUs, maxPulses);
    }

    // 1. Rubicson-Temperatur (36-bit: ID | batt | 0 | ch | temp12 | 0xF | CRC8)
    if (encoder->format == TemperatureFormat::Rubicson) {
        uint8_t b[4];
        b[0] = idByte;
        b[1] = static_cast<uint8_t>((batt << 7) | (chIdx << 4) | ((temp12 >> 8) & 0x0F));
        b[2] = static_cast<uint8_t>(temp12 & 0xFF);
        b[3] = 0xF0;
        uint8_t crc = crc8Rubicson(b, 4);

        uint64_t frame36 = 0;
        frame36 |= (static_cast<uint64_t>(b[0]) << 28);
        frame36 |= (static_cast<uint64_t>(b[1]) << 20);
        frame36 |= (static_cast<uint64_t>(b[2]) << 12);
        frame36 |= (static_cast<uint64_t>(0x0Fu) << 8);
        frame36 |= static_cast<uint64_t>(crc);

        return encodePulseDistance(frame36, 36, 500, 1000, 2000, 4000, repeats,
                                   outPulsesUs, maxPulses);
    }

    // Nexus-TH: ID | battery | 0 | channel | temperature | 0xF | humidity
    uint64_t frame36 = 0;
    frame36 |= (static_cast<uint64_t>(idByte) << 28);
    frame36 |= (static_cast<uint64_t>(batt) << 27);
    frame36 |= (static_cast<uint64_t>(chIdx) << 24);
    frame36 |= (static_cast<uint64_t>(temp12) << 12);
    frame36 |= (static_cast<uint64_t>(0x0Fu) << 8);
    frame36 |= static_cast<uint64_t>(humByte);

    return encodePulseDistance(frame36, 36, 500, 1000, 2000, 4000, repeats,
                               outPulsesUs, maxPulses);
}

TxResult transmitOokPulses(float          freqMhz,
                           const int32_t* pulsesUs,
                           size_t         pulseCount,
                           bool           resumeRx,
                           bool           (*cancel)(void*),
                           void*          cancelContext) {
    if (!pulsesUs || pulseCount == 0) {
        return TxResult{false, "Empty TX buffer"};
    }

    const size_t itemCount = pulseCount / 2 + pulseCount % 2;
    std::unique_ptr<rmt_item32_t[]> items(new (std::nothrow) rmt_item32_t[itemCount]{});
    if (!items) return TxResult{false, "Out of TX memory"};

    for (size_t i = 0; i < pulseCount; i++) {
        const int32_t pulse = pulsesUs[i];
        if (pulse == 0 || pulse < -kMaxOokPulseUs || pulse > kMaxOokPulseUs) {
            return TxResult{false, "Invalid TX pulse duration"};
        }
        const uint16_t duration = static_cast<uint16_t>(abs(pulse));
        auto& item = items[i / 2];
        if (i % 2 == 0) {
            item.level0 = pulse > 0;
            item.duration0 = duration;
        } else {
            item.level1 = pulse > 0;
            item.duration1 = duration;
        }
    }

    const bool wasActive = rfActive();
    if (!rfStop()) return TxResult{false, "Could not stop RX"};
    const TxResult res = sendRadioPulses(
        freqMhz, items.get(), static_cast<int>(itemCount), cancel, cancelContext);
    if (wasActive && resumeRx) delay(15);
    if (!rfReinit(wasActive && resumeRx)) {
        return TxResult{false, "RX resume failed"};
    }

    return res;
}

}  // namespace acme433::core
