/* SPDX-License-Identifier: MIT */
#pragma once

#include "core/rf.h"

namespace acme433::core {

struct WeatherField {
    const char* label;
    const char* unit;
    float minimum;
    float maximum;
    uint8_t decimals;
};

struct WeatherBurst {
    uint8_t minimum;
    uint8_t maximum;
    uint8_t normal;
};

bool canEditWeather(const RfDecoded& report);
bool isWeatherWireField(const char* key);
const char* weatherTxModel(const char* decoderKey);
bool weatherField(const RfDecoded& report, uint8_t index, WeatherField& field);
bool setWeatherField(RfDecoded& report, uint8_t index, float value);
WeatherBurst weatherBurst(const RfDecoded& report);
size_t buildWeatherPulses(const RfDecoded& report, int32_t* pulses, size_t capacity,
                          uint8_t repeats = 0);

}  // namespace acme433::core
