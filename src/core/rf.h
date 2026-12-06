/*
- ACME-433 - 433 MHz receive core interface.
- SPDX-License-Identifier: MIT
 */

#pragma once

#include <stddef.h>
#include <stdint.h>

namespace acme433::core {

struct RfDecoded {
    struct Pair {
        char key[20];
        char val[32];
    };

    char     model[32];
    char     protocol[16];
    char     mic[12];
    char     mod[12];
    int16_t  rssi;
    float    freq;
    uint32_t time;
    uint32_t ookCapture;
    Pair     pairs[12];
    uint8_t  pairCount;
};

struct RfRaw {
    uint32_t duration;
    uint16_t pulses;
    int16_t  rssi;
    uint32_t time;
};

struct RfSeen {
    RfDecoded report;
    char     id[32];
    char     channel[16];
    uint32_t count;
};

struct RfProtocol {
    const char* name;
    const char* key;
};

struct RfStats {
    uint32_t messages;
    uint32_t signals;
    uint32_t ignored;
    uint32_t unparsed;
    int16_t  currentRssi;
    int16_t  threshold;
    int16_t  averageRssi;
};

bool rfStart();
bool rfReinit(bool start);
bool rfStop();
bool rfActive();
void rfLoop();

void  rfSetFrequency(float mhz);
void  rfSetMode(uint8_t index);
float rfCurrentFrequency();

void rfSetBeepEnabled(bool enabled);
bool rfBeepEnabled();

uint8_t          rfDecodedCount();
bool             rfDecoded(uint8_t index, RfDecoded& report);

constexpr size_t kOokCaptureMaxPulses = 1024;
size_t rfCopyOokCapture(uint32_t capture, int32_t* pulses, size_t capacity);

uint8_t      rfRawCount();
const RfRaw* rfRaw(uint8_t index);

uint8_t       rfSeenCount();
bool          rfSeen(uint8_t index, RfSeen& device);

uint8_t    rfProtocolCount(bool ook);
RfProtocol rfProtocol(bool ook, uint8_t index);

RfStats rfStats();

}  // namespace acme433::core
