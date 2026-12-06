/* SPDX-License-Identifier: MIT */
#include "core/weather_frame.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

extern "C" {
#include <bit_util.h>
}

namespace acme433::core {
namespace {

enum class Format {
    Nexus, NexusT, Rubicson, Afw, Ahfl, TwinPlus, Prologue, Gt02, TfaPool,
    Esperanza, Bresser, Hg02832, Tx141Th, Tfa303221, Gt03, Wh0530
};

struct Profile {
    const char* model;
    const char* decoder;
    Format format;
    WeatherBurst burst;
    uint8_t firstChannel;
    uint8_t lastChannel;
    float minTemp;
    float maxTemp;
    uint8_t minHumidity;
    uint8_t maxHumidity;
    bool needsPayload = false;
};

constexpr Profile kProfiles[] = {
    {"Nexus-TH", "nexus", Format::Nexus, {4, 6, 8}, 1, 3, -204.8f, 204.7f, 1, 100},
    {"Nexus-T", "nexus", Format::NexusT, {4, 6, 8}, 1, 3, -204.8f, 204.7f, 0, 0},
    {"Rubicson-Temperature", "rubicson", Format::Rubicson, {4, 6, 8}, 1, 3, -204.8f, 204.7f, 0, 0},
    {"Auriol-AFW2A1", "auriol_afw2a1", Format::Afw, {12, 12, 12}, 1, 3, -51.1f, 76.7f, 0, 100},
    {"Auriol-AHFL", "auriol_ahfl", Format::Ahfl, {4, 6, 8}, 1, 3, -204.8f, 204.7f, 0, 100},
    {"TFA-TwinPlus", "tfa_twin_plus_303049", Format::TwinPlus, {4, 6, 6}, 0, 3, -51.2f, 51.1f, 0, 99, true},
    {"Prologue-TH", "prologue", Format::Prologue, {4, 7, 7}, 1, 3, -204.8f, 204.7f, 0, 100},
    {"GT-WT02", "gt_wt_02", Format::Gt02, {4, 6, 6}, 1, 3, -204.8f, 204.7f, 0, 100},
    {"TFA-Pool", "tfa_pool_thermometer", Format::TfaPool, {10, 10, 10}, 0, 3, -204.7f, 204.7f, 0, 0, true},
    {"Esperanza-EWS", "esperanza_ews", Format::Esperanza, {6, 6, 6}, 1, 3, -67.7f, 159.7f, 0, 100, true},
    {"Bresser-3CH", "bresser_3ch", Format::Bresser, {4, 15, 15}, 1, 3, -28.8f, 71.1f, 0, 100, true},
    {"Auriol-HG02832", "auriol_hg02832", Format::Hg02832, {4, 6, 6}, 1, 3, -204.8f, 204.7f, 0, 100},
    {"LaCrosse-TX141THBv2", "lacrosse_tx141x", Format::Tx141Th, {4, 6, 4}, 0, 3, -40, 140, 1, 100},
    {"TFA-303221", "tfa_30_3221", Format::Tfa303221, {4, 6, 4}, 1, 3, -40, 140, 0, 100},
    {"GT-WT03", "gt_wt_03", Format::Gt03, {4, 10, 10}, 1, 3, -50.1f, 70.1f, 0, 100},
    {"Fineoffset-WH0530", "fineoffset_WH0530", Format::Wh0530, {2, 4, 2}, 0, 0, -40, 164.7f, 0, 0},
};

const Profile* findProfile(const RfDecoded& report) {
    if (report.mod[0] && strcmp(report.mod, "OOK") != 0) return nullptr;
    for (const auto& profile : kProfiles) {
        if (strcmp(profile.model, report.model) == 0) return &profile;
    }
    return nullptr;
}

const char* valueOf(const RfDecoded& report, const char* key) {
    for (uint8_t i = 0; i < report.pairCount; ++i) {
        if (strcmp(report.pairs[i].key, key) == 0) return report.pairs[i].val;
    }
    return nullptr;
}

float numberOf(const RfDecoded& report, const char* key, float absent = NAN) {
    const char* text = valueOf(report, key);
    if (!text) return absent;
    char* end = nullptr;
    const float value = strtof(text, &end);
    return end != text && *end == '\0' && std::isfinite(value) ? value : NAN;
}

bool flagOf(const RfDecoded& report, const char* key) {
    const char* text = valueOf(report, key);
    return text && (strcmp(text, "1") == 0 || strcmp(text, "Yes") == 0);
}

unsigned nibbleSum(unsigned byte) {
    return (byte >> 4) + (byte & 15);
}

class Waveform {
public:
    Waveform(int32_t* output, size_t capacity) : m_output(output), m_capacity(capacity) {}

    void pair(int mark, int space) {
        if (m_count > m_capacity || m_capacity - m_count < 2) {
            m_valid = false;
            return;
        }
        m_output[m_count++] = mark;
        m_output[m_count++] = -space;
    }

    void ppm(uint64_t bits, int count, int mark, int zero, int one) {
        for (int bit = count - 1; bit >= 0; --bit) {
            pair(mark, (bits >> bit & 1) ? one : zero);
        }
    }

    void pwm(uint64_t bits, int count, int shortMark, int longMark, int period, int endGap) {
        for (int bit = count - 1; bit >= 0; --bit) {
            const int mark = (bits >> bit & 1) ? shortMark : longMark;
            pair(mark, bit == 0 ? endGap : period - mark);
        }
    }

    size_t size() const { return m_valid ? m_count : 0; }

private:
    int32_t* m_output;
    size_t m_capacity;
    size_t m_count = 0;
    bool m_valid = true;
};

uint64_t pack(const uint8_t* bytes, size_t count) {
    uint64_t frame = 0;
    for (size_t i = 0; i < count; ++i) frame = (frame << 8) | bytes[i];
    return frame;
}

void repeatedPpm(Waveform& wave, uint64_t bits, int count, int repeats,
                 int mark, int zero, int one, int separator, bool leadingSync = false) {
    if (leadingSync) wave.pair(mark, separator);
    for (int i = 0; i < repeats; ++i) {
        wave.ppm(bits, count, mark, zero, one);
        wave.pair(mark, separator);
    }
}

void repeatedPwm(Waveform& wave, uint64_t bits, int count, int repeats,
                 int shortMark, int longMark, int period, int endGap,
                 int syncMark = 0, int syncGap = 0, int syncCount = 0) {
    for (int i = 0; i < repeats; ++i) {
        for (int sync = 0; sync < syncCount; ++sync) wave.pair(syncMark, syncGap);
        wave.pwm(bits, count, shortMark, longMark, period, endGap);
    }
}

uint8_t gt03Checksum(const uint8_t* bytes) {
    uint8_t sum = 0x2d;
    for (size_t i = 0; i < 4; ++i) {
        uint16_t key = 0x3100;
        for (int bit = 7; bit >= 0; --bit, key >>= 1) {
            if (bytes[i] & (1u << bit)) sum ^= static_cast<uint8_t>(key);
        }
    }
    return sum;
}

bool originalBytes(const RfDecoded& report, uint8_t (&bytes)[5]) {
    const char* text = valueOf(report, "frame_payload");
    if (!text || strlen(text) != 10) return false;
    for (uint8_t& byte : bytes) {
        char hex[] = {text[0], text[1], '\0'};
        char* end = nullptr;
        const unsigned long value = strtoul(hex, &end, 16);
        if (end != hex + 2 || value > 255) return false;
        byte = static_cast<uint8_t>(value);
        text += 2;
    }
    return true;
}

bool encode(Waveform& wave, const RfDecoded& report, const Profile& profile, int repeats) {
    const float temperature = numberOf(report, "temperature_C");
    const float humidity = numberOf(report, "humidity", -1);
    const float channel = numberOf(report, "channel", profile.firstChannel);
    const float id = numberOf(report, "id");
    const float battery = numberOf(report, "battery_ok");
    if (!std::isfinite(temperature) || temperature < profile.minTemp || temperature > profile.maxTemp ||
        !std::isfinite(humidity) || humidity < -1 || humidity > 127 ||
        !std::isfinite(channel) || channel < 0 || channel > 4 || channel != std::trunc(channel) ||
        !std::isfinite(id) || id < 0 || id > 255 || id != std::trunc(id) ||
        (battery != 0 && battery != 1)) return false;

    const unsigned deviceId = static_cast<unsigned>(id);
    const unsigned ch = static_cast<unsigned>(channel);
    const unsigned channelBits = ch < profile.firstChannel ? 0 : ch - profile.firstChannel;
    const unsigned batteryOk = static_cast<unsigned>(battery);
    const unsigned low = 1 - batteryOk;
    const unsigned button = flagOf(report, "button");
    const unsigned temp = static_cast<unsigned>(std::lround(temperature * 10)) & 0xFFF;
    const auto hum = static_cast<unsigned>(std::lround(std::max(0.0f, humidity)));
    const unsigned celsiusOffset = static_cast<unsigned>(std::lround(temperature * 10) + 500);
    const unsigned fahrenheitOffset = static_cast<unsigned>(std::lround(temperature * 18 + 1220));
    const auto narrow = [](unsigned value) { return static_cast<uint8_t>(value); };
    const auto byte2 = [&](unsigned flags, unsigned degrees) { return narrow(flags | (degrees >> 8)); };
    uint8_t original[5]{};
    if (profile.needsPayload && !originalBytes(report, original)) return false;

    switch (profile.format) {
        case Format::Nexus:
        case Format::NexusT:
        case Format::Rubicson:
        case Format::Afw:
        case Format::Ahfl: {
            const bool auriol = profile.format == Format::Afw || profile.format == Format::Ahfl;
            const unsigned test = auriol ? button : flagOf(report, "test");
            uint8_t bytes[] = {narrow(deviceId), byte2((batteryOk << 7) | (test << 6) |
                              (channelBits << 4), temp), narrow(temp), 0xF0};
            const uint64_t header = pack(bytes, 3);
            if (profile.format == Format::Rubicson) {
                repeatedPpm(wave, (header << 12) | 0xF00u | crc8(bytes, 4, 0x31, 0x6C),
                            36, repeats, 500, 1000, 2000, 4000);
            } else if (profile.format == Format::Afw) {
                repeatedPpm(wave, (header << 12) | 0xA00u | hum, 36, repeats, 500, 576, 1536, 3000);
            } else if (profile.format == Format::Ahfl) {
                const uint64_t payload = (header << 12) | (hum << 5) | 4u;
                unsigned checksum = 0;
                for (uint64_t nibbles = payload; nibbles; nibbles >>= 4) checksum += nibbles & 15;
                repeatedPpm(wave, (payload << 6) | (checksum & 63), 42, repeats, 500, 2100, 4150, 8000);
            } else {
                const unsigned tail = profile.format == Format::NexusT ? 0 : hum;
                if (profile.format == Format::Nexus && !tail) return false;
                repeatedPpm(wave, (header << 12) | 0xF00u | tail, 36, repeats, 500, 1000, 2000, 4000);
            }
            break;
        }
        case Format::TwinPlus: {
            if (hum > 99) return false;
            const bool negative = std::lround(temperature * 10) < 0;
            const unsigned degrees = temp & 0x1FF;
            uint8_t bytes[] = {
                narrow((original[0] & 0xF3) | (ch << 2)),
                narrow((original[1] & 0x70) | (low << 7) | (reverse8(narrow(degrees << 4)) & 15)),
                narrow((reverse8(narrow(degrees >> 4)) & 0xF8) | (negative ? 7 : 0)),
                narrow(reverse8(narrow(hum + 28)) | (original[3] & 1))
            };
            unsigned checksum = 0;
            for (const uint8_t byte : bytes) checksum += nibbleSum(reverse8(byte));
            repeatedPpm(wave, (pack(bytes, 4) << 4) | (reverse8(checksum & 15) >> 4),
                        36, repeats, 500, 2000, 4000, 9000);
            break;
        }
        case Format::Prologue: {
            const float type = numberOf(report, "subtype");
            if (type != 5 && type != 9) return false;
            const uint64_t header = (static_cast<unsigned>(type) << 8) | deviceId;
            const unsigned flags = (batteryOk << 3) | (button << 2) | channelBits;
            repeatedPpm(wave, (header << 24) | (flags << 20) | (temp << 8) |
                        (humidity < 0 ? 0xCC : hum), 36, repeats, 500, 2000, 4000, 9000, true);
            break;
        }
        case Format::Gt02: {
            const unsigned rh = hum <= 10 ? 10 : (hum > 90 ? 110 : hum);
            uint8_t bytes[] = {narrow(deviceId), byte2((low << 7) | (button << 6) |
                               (channelBits << 4), temp), narrow(temp), narrow(rh << 1)};
            const unsigned checksum = nibbleSum(bytes[0]) + nibbleSum(bytes[1]) +
                                      nibbleSum(bytes[2]) + nibbleSum(bytes[3]);
            const float header = numberOf(report, "frame_prefix", -1);
            if (header != -1 && (header < 0 || header > 3 || header != std::trunc(header))) return false;
            const bool longVariant = header >= 0;
            const auto prefix = static_cast<uint64_t>(longVariant ? header : 0);
            repeatedPpm(wave, (prefix << 37) | (pack(bytes, 4) << 5) | (checksum & 63),
                        longVariant ? 39 : 37, repeats, 500, 2000, 4000, 9000);
            break;
        }
        case Format::TfaPool: {
            const unsigned flags = (ch << 2) | (batteryOk << 1) | ((original[3] >> 4) & 1);
            const unsigned check = nibbleSum(deviceId) + nibbleSum(temp >> 4) + (temp & 15) + flags - 1;
            const uint64_t frame = ((check & 15) << 24) | (deviceId << 16) | (temp << 4) | flags;
            repeatedPpm(wave, frame, 28, repeats, 500, 2000, 4600, 8900);
            break;
        }
        case Format::Esperanza: {
            const unsigned flags = (original[4] & 0xB0) | (low << 6);
            const unsigned swapped = ((hum & 15) << 4) | (hum >> 4);
            uint8_t bytes[] = {narrow(deviceId), narrow((original[1] & 0xC0) | (channelBits << 4) |
                               (fahrenheitOffset & 15)), narrow(((fahrenheitOffset >> 8) & 15) |
                               (fahrenheitOffset & 0xF0)), narrow(swapped), narrow(flags)};
            bytes[4] |= crc4(bytes, 4, 0x3, 0) ^ (flags >> 4);
            wave.pair(500, 5200);
            wave.pair(500, 5200);
            for (int i = 0; i < repeats; ++i) {
                wave.ppm(pack(bytes, 5), 42, 500, 2000, 4000);
                wave.pair(500, 5200);
                wave.pair(500, i + 1 == repeats ? 10000 : 5200);
            }
            break;
        }
        case Format::Bresser: {
            uint8_t bytes[] = {narrow(deviceId), byte2((low << 7) | (original[1] & 0x40) |
                               (ch << 4), fahrenheitOffset), narrow(fahrenheitOffset), narrow(hum), 0};
            bytes[4] = narrow(add_bytes(bytes, 4));
            repeatedPwm(wave, ~pack(bytes, 5), 40, repeats, 250, 500, 750, 900, 750, 750, 4);
            break;
        }
        case Format::Hg02832: {
            uint8_t bytes[] = {narrow(deviceId), narrow(hum), byte2((low << 7) | (button << 6) |
                               (channelBits << 4), temp), narrow(temp), 0};
            const uint8_t parity = bytes[0] ^ bytes[1] ^ bytes[2] ^ bytes[3];
            bytes[4] = crc8(&parity, 1, 0x31, 0x53);
            for (int i = 0; i < repeats; ++i) {
                wave.pair(612, 400);
                for (int sync = 0; sync < 3; ++sync) wave.pair(860, 860);
                wave.pwm(~pack(bytes, 5), 40, 252, 612, 864, 63000);
            }
            break;
        }
        case Format::Tx141Th:
        case Format::Tfa303221: {
            const bool tfa = profile.format == Format::Tfa303221;
            const unsigned test = flagOf(report, tfa ? "sendmode" : "test");
            uint8_t bytes[] = {narrow(deviceId), byte2((low << 7) | (test << 6) |
                               (channelBits << 4), celsiusOffset), narrow(celsiusOffset), narrow(hum), 0};
            bytes[4] = lfsr_digest8_reflect(bytes, 4, 0x31, 0xf4);
            uint64_t bits = pack(bytes, 5);
            int width = 40;
            const float tail = numberOf(report, "frame_tail", -1);
            if (tail == 0 || tail == 1) {
                bits = (bits << 1) | static_cast<unsigned>(tail);
                width = 41;
            } else if (tail != -1) {
                return false;
            }
            repeatedPwm(wave, ~bits, width, repeats, tfa ? 235 : 208,
                        tfa ? 480 : 417, 625, 810, 833, 820, 4);
            break;
        }
        case Format::Gt03: {
            const unsigned rh = hum <= 10 ? 10 : (hum > 95 ? 110 : hum);
            uint8_t bytes[] = {narrow(deviceId), narrow(rh), byte2((low << 7) | (button << 6) |
                               (channelBits << 4), temp), narrow(temp), 0};
            bytes[4] = gt03Checksum(bytes);
            repeatedPwm(wave, ~(pack(bytes, 5) << 1), 41, repeats, 256, 625, 875, 1150, 855, 875, 1);
            break;
        }
        case Format::Wh0530: {
            const float rain = numberOf(report, "rain_mm");
            if (!std::isfinite(rain) || rain < 0 || rain > 19660.5f) return false;
            const unsigned tips = static_cast<unsigned>(std::lround(rain / 0.3f));
            const unsigned degrees = static_cast<unsigned>(std::lround(temperature * 10) + 400);
            uint8_t bytes[] = {narrow(0x30 | (deviceId >> 4)),
                narrow((deviceId << 4) | (low << 3) | (degrees >> 8)),
                narrow(degrees), narrow(tips), narrow(tips >> 8), 0xFF, 0, 0};
            bytes[6] = crc8(bytes, 6, 0x31, 0);
            bytes[7] = narrow(add_bytes(bytes, 7));
            for (int i = 0; i < repeats; ++i) {
                for (int preamble = 0; preamble < 7; ++preamble) wave.pair(504, 960);
                // Both symbols have a fixed 960 us low interval.
                const uint64_t payload = pack(bytes, 8);
                for (int bit = 63; bit >= 0; --bit) {
                    wave.pair((payload >> bit & 1) ? 504 : 1480, bit ? 960 : 2400);
                }
            }
            break;
        }
    }
    return true;
}

}  // namespace

const char* weatherTxModel(const char* decoderKey) {
    if (!decoderKey) return nullptr;
    for (const auto& profile : kProfiles) {
        if (strcmp(profile.decoder, decoderKey) == 0) return profile.model;
    }
    return nullptr;
}

bool canEditWeather(const RfDecoded& report) {
    const Profile* profile = findProfile(report);
    if (!profile || !std::isfinite(numberOf(report, "temperature_C")) ||
        !std::isfinite(numberOf(report, "id")) || !std::isfinite(numberOf(report, "battery_ok")) ||
        (profile->lastChannel && !std::isfinite(numberOf(report, "channel")))) return false;
    if (profile->format == Format::Prologue && !std::isfinite(numberOf(report, "subtype"))) return false;
    if (profile->format == Format::Wh0530 && !std::isfinite(numberOf(report, "rain_mm"))) return false;
    uint8_t original[5];
    return !profile->needsPayload || originalBytes(report, original);
}

bool isWeatherWireField(const char* key) {
    return strcmp(key, "frame_payload") == 0 || strcmp(key, "frame_prefix") == 0 ||
           strcmp(key, "frame_tail") == 0;
}

bool weatherField(const RfDecoded& report, uint8_t index, WeatherField& field) {
    const Profile* profile = findProfile(report);
    if (!profile || index >= report.pairCount) return false;
    const char* key = report.pairs[index].key;
    if (strcmp(key, "temperature_C") == 0) {
        field = {"Temperature", "C", profile->minTemp, profile->maxTemp, 1};
    } else if (strcmp(key, "humidity") == 0 && profile->maxHumidity) {
        field = {"Humidity", "%", static_cast<float>(profile->minHumidity),
                 static_cast<float>(profile->maxHumidity), 0};
    } else if (strcmp(key, "battery_ok") == 0) {
        field = {"Battery", "", 0, 1, 0};
    } else if (strcmp(key, "channel") == 0 && profile->lastChannel) {
        field = {"Channel", "", static_cast<float>(profile->firstChannel),
                 static_cast<float>(profile->lastChannel), 0};
    } else if (strcmp(key, "rain_mm") == 0 && profile->format == Format::Wh0530) {
        field = {"Rain counter", "mm", 0, 19660.5f, 1};
    } else {
        return false;
    }
    return true;
}

bool setWeatherField(RfDecoded& report, uint8_t index, float value) {
    WeatherField field;
    if (!weatherField(report, index, field) || !std::isfinite(value) ||
        value < field.minimum || value > field.maximum) return false;
    if (!field.decimals && value != std::trunc(value)) return false;
    if (strcmp(report.pairs[index].key, "humidity") == 0) {
        const auto format = findProfile(report)->format;
        const int max = format == Format::Gt02 ? 90 : format == Format::Gt03 ? 95 : 100;
        if (value != 0 && value != 100 && (value <= 10 || value > max) && max != 100) return false;
    }
    if (strcmp(report.pairs[index].key, "rain_mm") == 0) {
        value = std::round(value / 0.3f) * 0.3f;
    }
    auto& pair = report.pairs[index];
    snprintf(pair.val, sizeof(pair.val), "%.*f", field.decimals, value);
    return true;
}

WeatherBurst weatherBurst(const RfDecoded& report) {
    const auto* profile = findProfile(report);
    return profile ? profile->burst : WeatherBurst{};
}

size_t buildWeatherPulses(const RfDecoded& report, int32_t* pulses, size_t capacity, uint8_t repeats) {
    const auto* profile = findProfile(report);
    if (!pulses || !profile || !canEditWeather(report)) return 0;
    if (repeats && (repeats < profile->burst.minimum || repeats > profile->burst.maximum)) return 0;
    Waveform wave(pulses, capacity);
    return encode(wave, report, *profile, repeats ? repeats : profile->burst.normal) ? wave.size() : 0;
}

}  // namespace acme433::core
