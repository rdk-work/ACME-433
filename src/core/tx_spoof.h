/*
- ACME-433 - OOK transmit helper for CC1101 (U219).
- SPDX-License-Identifier: MIT
 */

#pragma once

#include <stddef.h>
#include <stdint.h>

#include "core/rf.h"

namespace acme433::core {

constexpr int32_t kMaxOokPulseUs = 0x7FFF;
constexpr uint32_t kMaxOokReplayDurationUs = 2000000;
constexpr int32_t kMaxOokSpaceUs = static_cast<int32_t>(kMaxOokReplayDurationUs);

struct TxResult {
    bool ok;
    char status[48];
    bool cancelled = false;
};

// Transmits an OOK pulse train (microseconds: positive = TX ON, negative = TX OFF)
// on the given frequency (MHz) using CC1101 on U219, then restores RX if needed.
TxResult transmitOokPulses(float          freqMhz,
                           const int32_t* pulsesUs,
                           size_t         pulseCount,
                           bool           resumeRx = true,
                           bool           (*cancel)(void*) = nullptr,
                           void*          cancelContext = nullptr);

}  // namespace acme433::core
