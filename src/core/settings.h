/*
 * ACME-433 - user settings.
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <cstdint>

namespace acme433::core {

// Screen dim / full-off timeouts, in seconds.
inline constexpr uint8_t  kDimCount = 6;
inline constexpr uint16_t kDimOptions[kDimCount] = {15, 30, 60, 120, 300, 600};

// Receive frequencies, in MHz. Persisted as the key string. The
// Hydra cap's CC1101 covers 300-348 / 387-464 / 779-928 MHz, so all
// three ISM presets are valid for it.
inline constexpr uint8_t kFreqCount = 3;
inline constexpr float   kFreqOptions[kFreqCount] = {433.92f, 868.30f, 915.00f};
inline constexpr const char* kFreqKeys[kFreqCount] = {"433.92", "868.30",
                                                      "915.00"};

// Receive modulation: the radio demodulates one mode per session.
// OOK matches the 170 OOK decoders, FSK the 75 FSK decoders.
inline constexpr uint8_t     kModCount = 2;
inline constexpr const char* kModNames[kModCount] = {"OOK", "FSK"};
inline constexpr const char* kModKeys[kModCount] = {"ook", "fsk"};

struct Settings {
    uint8_t freq = 0;  // index into kFreqKeys
    uint8_t mod = 0;   // index into kModKeys (OOK)
    uint8_t dim = 1;   // index into kDimOptions (30 s)
    uint8_t off = 2;   // index into kDimOptions (60 s)
};

const Settings& settings();
const char*     setFreq(uint8_t index);
const char*     setMod(uint8_t index);
const char*     setDim(uint8_t index);
const char*     setOff(uint8_t index);

// True once the SD card has been brought up (best-effort at boot).
bool sdReady();

}  // namespace acme433::core
