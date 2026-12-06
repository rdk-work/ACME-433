/*
- ACME-433 - OOK transmit implementation.
- SPDX-License-Identifier: MIT
 */

#include "core/tx_spoof.h"

#include <Arduino.h>
#include <RadioLib.h>
#include <SPI.h>
#include <driver/rmt.h>
#include <algorithm>
#include <memory>
#include <new>

#include "config.h"
#include "core/rf.h"

extern SPIClass newSPI;

namespace acme433::core {
namespace {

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

TxResult transmitOokPulses(float          freqMhz,
                           const int32_t* pulsesUs,
                           size_t         pulseCount,
                           bool           resumeRx,
                           bool           (*cancel)(void*),
                           void*          cancelContext) {
    if (!pulsesUs || pulseCount == 0) {
        return TxResult{false, "Empty TX buffer"};
    }

    size_t segmentCount = 0;
    uint32_t totalUs = 0;
    for (size_t i = 0; i < pulseCount; ++i) {
        const int32_t pulse = pulsesUs[i];
        if (pulse == 0 || pulse < -kMaxOokSpaceUs || pulse > kMaxOokPulseUs) {
            return TxResult{false, "Invalid TX pulse duration"};
        }
        const uint32_t duration = pulse > 0 ? pulse : -pulse;
        totalUs += duration;
        if (totalUs > kMaxOokReplayDurationUs) return TxResult{false, "TX signal over 2 s"};
        segmentCount += (duration + kMaxOokPulseUs - 1) / kMaxOokPulseUs;
    }

    const size_t itemCount = (segmentCount + 1) / 2;
    std::unique_ptr<rmt_item32_t[]> items(new (std::nothrow) rmt_item32_t[itemCount]{});
    if (!items) return TxResult{false, "Out of TX memory"};

    size_t segment = 0;
    for (size_t i = 0; i < pulseCount; i++) {
        const int32_t pulse = pulsesUs[i];
        int32_t remaining = pulse > 0 ? pulse : -pulse;
        while (remaining) {
            const uint16_t duration = std::min(remaining, kMaxOokPulseUs);
            auto& item = items[segment / 2];
            if (segment % 2 == 0) {
                item.level0 = pulse > 0;
                item.duration0 = duration;
            } else {
                item.level1 = pulse > 0;
                item.duration1 = duration;
            }
            remaining -= duration;
            ++segment;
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
