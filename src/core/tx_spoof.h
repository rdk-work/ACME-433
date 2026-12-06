/*
- ACME-433 - OOK transmit & temperature sensor spoofing helper for CC1101 (U219).
- Supports Nexus-TH, Rubicson-Temperature and selected Auriol models.
- SPDX-License-Identifier: MIT
 */

#pragma once

#include <stddef.h>
#include <stdint.h>

#include "core/rf.h"

namespace acme433::core {

constexpr int32_t kMaxOokPulseUs = 0x7FFF;
constexpr uint32_t kMaxOokReplayDurationUs = 2000000;

struct TxResult {
    bool ok;
    char status[48];
    bool cancelled = false;
};

bool canEditTemperature(const RfDecoded& report);
const char* temperatureTxModel(const char* decoderKey);

// Builds a protocol-aware OOK pulse train (microseconds: +mark / -space)
// from a decoded sensor report with an overridden temperature value.
size_t buildSpoofedSensorPulses(const RfDecoded& src,
                                float          newTempC,
                                int32_t*       outPulsesUs,
                                size_t         maxPulses,
                                uint8_t        repeats = 0);

// Transmits an OOK pulse train (microseconds: positive = TX ON, negative = TX OFF)
// on the given frequency (MHz) using CC1101 on U219, then restores RX if needed.
TxResult transmitOokPulses(float          freqMhz,
                           const int32_t* pulsesUs,
                           size_t         pulseCount,
                           bool           resumeRx = true,
                           bool           (*cancel)(void*) = nullptr,
                           void*          cancelContext = nullptr);

}  // namespace acme433::core
