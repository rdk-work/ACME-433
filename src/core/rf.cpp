/*
- ACME-433 - 433 MHz receive core (rtl_433_ESP wrapper).
- Adapted for M5Stack Cap CC1101 & NFC (U219).
- SPDX-License-Identifier: MIT
 */

#include "core/rf.h"

#include <M5Cardputer.h>
#include <SPI.h>
#include <rtl_433_ESP.h>
#include <signalDecoder.h>

#include <ArduinoJson.h>
#include <string.h>

#include "config.h"
#include "core/settings.h"
#include "core/tx_spoof.h"

extern SPIClass newSPI;

namespace acme433::core {
namespace {

rtl_433_ESP g_rf;
char        g_json[512];
bool        g_inited = false;
bool        g_active = false;
bool        g_beepEnabled = true;
float       g_currentFreq = 433.92f;
uint32_t    g_lastBeepMs = 0;

void playScanAlert(uint16_t freqHz, uint16_t durationMs) {
    if (!g_beepEnabled) return;
    uint32_t now = millis();
    if (now - g_lastBeepMs < 250) return;
    g_lastBeepMs = now;
    M5Cardputer.Speaker.tone(freqHz, durationMs);
}

// ---- M5Stack Cap CC1101 (U219) RF switch control ----
// RF_SW0 = GPIO 13, RF_SW1 = CC1101 GDO2 (register IOCFG2 @ 0x00)
// 315 MHz:     SW0=0, SW1=1 (IOCFG2 = 0x6F)
// 433 MHz:     SW0=1, SW1=0 (IOCFG2 = 0x2F)
// 868/915 MHz: SW0=1, SW1=1 (IOCFG2 = 0x6F)
bool setCapU219Band(float mhz) {
#ifdef CAP_U219
#ifdef NFC_CS_PIN
    pinMode(NFC_CS_PIN, OUTPUT);
    digitalWrite(NFC_CS_PIN, HIGH);
#endif

#ifdef RF_SW0_PIN
    pinMode(RF_SW0_PIN, OUTPUT);
    digitalWrite(RF_SW0_PIN, mhz >= 380.0f ? HIGH : LOW);
#endif
    const uint8_t iocfg2Val = mhz < 380.0f || mhz >= 600.0f ? 0x6F : 0x2F;

    pinMode(RF_MODULE_CS, OUTPUT);
    newSPI.beginTransaction(SPISettings(4000000, MSBFIRST, SPI_MODE0));
    digitalWrite(RF_MODULE_CS, LOW);

    uint32_t t0 = micros();
    while (digitalRead(RF_MODULE_MISO) == HIGH && (micros() - t0) < 2000) {}

    const bool ready = digitalRead(RF_MODULE_MISO) == LOW;
    if (ready) {
        newSPI.transfer(0x00);  // IOCFG2 single-byte write
        newSPI.transfer(iocfg2Val);
    }

    digitalWrite(RF_MODULE_CS, HIGH);
    newSPI.endTransaction();
    return ready;
#else
    return true;
#endif
}

// ---- decoded report ring ----

constexpr uint8_t kDecodedMax = 8;
constexpr uint8_t kPairMax = 12;
RfDecoded         g_decoded[kDecodedMax];
uint8_t           g_decodedHead = 0;
uint8_t           g_decodedN = 0;

// ---- raw signal ring ----

constexpr uint8_t kRawMax = 12;
RfRaw             g_raw[kRawMax];
uint8_t           g_rawHead = 0;
uint8_t           g_rawN = 0;

// ---- seen devices ----

constexpr uint8_t kSeenMax = 24;
RfSeen            g_seen[kSeenMax];
uint8_t           g_seenOrder[kSeenMax];
uint8_t           g_seenCount = 0;
portMUX_TYPE      g_reportsLock = portMUX_INITIALIZER_UNLOCKED;

// Keep recent waveforms separate from report history and copy only on open.
constexpr size_t kOokHistory = 8;
struct OokCapture {
    uint32_t id;
    uint16_t count;
    int16_t pulses[kOokCaptureMaxPulses];
};
OokCapture g_ookCaptures[kOokHistory];
uint32_t g_ookSequence = 0;

size_t countOokReplayPulses(const pulse_data_t& capture, size_t first) {
    if (capture.num_pulses <= first || capture.num_pulses > PD_MAX_PULSES ||
        (capture.num_pulses - first) * 2 > kOokCaptureMaxPulses + 2 ||
        !(capture.centerfreq_hz > 0)) return 0;
    uint32_t duration = 0;
    size_t count = 0;
    for (size_t i = first; i < capture.num_pulses; ++i) {
        const int mark = capture.pulse[i];
        const int gap = capture.gap[i];
        const bool last = i + 1 == capture.num_pulses;
        // The receiver counts its final slot even if an edge never closed it.
        if (last && mark == 0 && gap == 0) break;
        if (mark <= 0 || mark > kMaxOokPulseUs) return 0;
        duration += mark;
        ++count;
        // A final idle gap is implicit once TX stops.
        if (last && (gap == 0 || gap > kMaxOokPulseUs)) break;
        if (gap <= 0 || gap > kMaxOokPulseUs) return 0;
        duration += gap;
        ++count;
    }
    if (duration > kMaxOokReplayDurationUs || count > kOokCaptureMaxPulses) return 0;
    return count;
}

void storeOokCapture(const pulse_data_t& capture, size_t first, size_t count, RfDecoded& report) {
    if (++g_ookSequence == 0) ++g_ookSequence;
    auto& slot = g_ookCaptures[(g_ookSequence - 1) % kOokHistory];
    slot.id = g_ookSequence;
    slot.count = count;
    for (size_t i = 0; i < count; ++i) {
        const size_t pair = first + i / 2;
        slot.pulses[i] = i % 2 == 0 ? capture.pulse[pair] : -capture.gap[pair];
    }
    report.ookCapture = slot.id;
}

void pushDecoded(const RfDecoded& e) {
    g_decoded[g_decodedHead] = e;
    g_decodedHead = static_cast<uint8_t>((g_decodedHead + 1) % kDecodedMax);
    if (g_decodedN < kDecodedMax) g_decodedN++;
}

bool matchesLiveScan(const RfDecoded& report, float frequency, const char* mode) {
    const float offset = report.freq - frequency;
    return strcmp(report.mod, mode) == 0 && offset > -0.01f && offset < 0.01f;
}

void pushRaw(const RfRaw& r) {
    g_raw[g_rawHead] = r;
    g_rawHead = static_cast<uint8_t>((g_rawHead + 1) % kRawMax);
    if (g_rawN < kRawMax) g_rawN++;
}

void compactValue(JsonVariant v, char* out, size_t cap) {
    if (v.is<const char*>()) {
        snprintf(out, cap, "%s", v.as<const char*>());
    } else if (v.is<int64_t>() || v.is<int>()) {
        snprintf(out, cap, "%lld", v.as<int64_t>());
    } else if (v.is<float>() || v.is<double>()) {
        snprintf(out, cap, "%g", v.as<double>());
    } else if (v.is<bool>()) {
        snprintf(out, cap, "%d", v.as<bool>() ? 1 : 0);
    } else {
        serializeJson(v, out, cap);
    }
}

void updateSeen(const RfDecoded& report, const char* id, const char* channel) {
    uint8_t pos = 0;
    for (; pos < g_seenCount; pos++) {
        const auto& device = g_seen[g_seenOrder[pos]];
        if (strcmp(device.report.model, report.model) == 0 &&
            strcmp(device.id, id) == 0 && strcmp(device.channel, channel) == 0) break;
    }

    const bool found = pos < g_seenCount;
    uint8_t slot;
    if (found) {
        slot = g_seenOrder[pos];
    } else if (g_seenCount < kSeenMax) {
        slot = g_seenCount++;
    } else {
        pos = kSeenMax - 1;
        slot = g_seenOrder[pos];
    }
    for (uint8_t i = pos; i > 0; --i) g_seenOrder[i] = g_seenOrder[i - 1];
    g_seenOrder[0] = slot;

    auto& device = g_seen[slot];
    device.report = report;
    if (found) {
        device.count++;
    } else {
        snprintf(device.id, sizeof(device.id), "%s", id);
        snprintf(device.channel, sizeof(device.channel), "%s", channel);
        device.count = 1;
    }
}

void onMessage(char* message) {
    JsonDocument doc;
    if (deserializeJson(doc, message)) return;
    const char* model = doc["model"] | "";
    if (!model[0]) return;

    if (strcmp(model, "undecoded signal") == 0) {
        RfRaw raw;
        raw.duration = doc["duration"] | 0;
        raw.pulses = static_cast<uint16_t>(doc["pulses"] | 0);
        raw.rssi = static_cast<int16_t>(doc["rssi"] | 0);
        raw.time = millis();
        pushRaw(raw);
        playScanAlert(1200, 70);
        return;
    }

    RfDecoded e;
    memset(&e, 0, sizeof(e));
    strncpy(e.model, model, sizeof(e.model) - 1);
    if (doc["protocol"].is<int>()) {
        snprintf(e.protocol, sizeof(e.protocol), "[%d]",
                 doc["protocol"].as<int>());
    } else {
        strncpy(e.protocol, doc["protocol"] | "", sizeof(e.protocol) - 1);
    }
    strncpy(e.mic, doc["mic"] | "", sizeof(e.mic) - 1);
    const pulse_data_t* capture = currentDecodedCapture();
    const char* mode = capture ? (capture->capture_ook ? "OOK" : "FSK") : doc["mod"] | "";
    strncpy(e.mod, mode, sizeof(e.mod) - 1);
    e.rssi = static_cast<int16_t>(doc["rssi"] | 0);
    e.freq = capture ? capture->centerfreq_hz / 1.0e6f : 0.0f;
    if (e.freq == 0.0f) e.freq = doc["freq"] | doc["freq1"] | 0.0f;
    if (e.freq == 0.0f) {
        e.freq = kFreqOptions[settings().freq];
    }
    e.time = millis();

    struct Scored {
        RfDecoded::Pair pair;
        int8_t          score;
    };
    Scored scored[kPairMax];
    int    n = 0;
    for (JsonPair kv : doc.as<JsonObject>()) {
        const char* key = kv.key().c_str();
        if (strcmp(key, "model") == 0 || strcmp(key, "protocol") == 0 ||
            strcmp(key, "mic") == 0 || strcmp(key, "mod") == 0 ||
            strcmp(key, "freq") == 0 || strcmp(key, "freq1") == 0 ||
            strcmp(key, "freq2") == 0 || strcmp(key, "rssi") == 0 ||
            strcmp(key, "snr") == 0 || strcmp(key, "noise") == 0 ||
            strcmp(key, "duration") == 0 || strcmp(key, "time") == 0) {
            continue;
        }
        if (n >= kPairMax) break;
        char val[32];
        compactValue(kv.value(), val, sizeof(val));
        Scored* s = &scored[n++];
        snprintf(s->pair.key, sizeof(s->pair.key), "%s", key);
        snprintf(s->pair.val, sizeof(s->pair.val), "%s", val);
        s->score = 0;
        if (strstr(key, "temp") || strstr(key, "press") ||
            strstr(key, "humid") || strstr(key, "batt") ||
            strstr(key, "volt") || strstr(key, "wind") || strstr(key, "rain") ||
            strstr(key, "charge") || strstr(key, "count") ||
            strstr(key, "co2") || strstr(key, "pm") || strstr(key, "lvl")) {
            s->score = 1;
        } else if (strstr(key, "id") || strstr(key, "type") ||
                   strstr(key, "state") || strstr(key, "repeat") ||
                   strstr(key, "flags")) {
            s->score = 0;
        } else {
            s->score = -1;
        }
    }

    for (int i = 1; i < n; ++i) {
        Scored tmp = scored[i];
        int    j = i;
        while (j > 0 && scored[j - 1].score < tmp.score) {
            scored[j] = scored[j - 1];
            --j;
        }
        scored[j] = tmp;
    }
    e.pairCount = static_cast<uint8_t>(n);
    for (int i = 0; i < n; ++i) e.pairs[i] = scored[i].pair;

    char id[sizeof(RfSeen::id)] = {};
    char channel[sizeof(RfSeen::channel)] = {};
    if (!doc["id"].isNull()) compactValue(doc["id"], id, sizeof(id));
    const JsonVariant channelValue = doc["channel"].isNull()
                                         ? doc["ch"].as<JsonVariant>()
                                         : doc["channel"].as<JsonVariant>();
    if (!channelValue.isNull()) compactValue(channelValue, channel, sizeof(channel));

    const bool capturedOok = capture && capture->capture_ook;
    const size_t first = capturedOok && capture->num_pulses && capture->pulse[0] == 0 ? 1 : 0;
    const size_t replayCount = capturedOok ? countOokReplayPulses(*capture, first) : 0;
    portENTER_CRITICAL(&g_reportsLock);
    if (replayCount) storeOokCapture(*capture, first, replayCount, e);
    pushDecoded(e);
    updateSeen(e, id, channel);
    portEXIT_CRITICAL(&g_reportsLock);
    playScanAlert(2100, 120);
}

}  // namespace

size_t rfCopyOokCapture(uint32_t capture, int32_t* pulses, size_t capacity) {
    if (!capture || !pulses) return 0;
    portENTER_CRITICAL(&g_reportsLock);
    const auto& slot = g_ookCaptures[(capture - 1) % kOokHistory];
    const size_t count = slot.id == capture && slot.count <= capacity ? slot.count : 0;
    for (size_t i = 0; i < count; ++i) pulses[i] = slot.pulses[i];
    portEXIT_CRITICAL(&g_reportsLock);
    return count;
}

bool rfStart() {
    if (g_active) return true;
    if (g_inited && !rfStop()) return false;
    const auto& config = settings();
    const float freq = kFreqOptions[config.freq];
    const bool ook = config.mod == 0;
    if (!g_inited || rtl_433_ESP::ookModulation != ook) {
        g_inited = false;
        rtl_433_ESP::ookModulation = ook;
        const int16_t state = g_rf.initReceiver(pin::kCc1101Gdo, freq);
        if (state != RADIOLIB_ERR_NONE) {
            Serial.printf("[rf] RX init error: %d\n", state);
            return false;
        }
        g_inited = true;
        g_rf.setCallback(onMessage, g_json, sizeof(g_json));
    } else if (g_rf.setFrequency(freq) != RADIOLIB_ERR_NONE) {
        Serial.println("[rf] RX restart failed");
        return false;
    }
    if (!setCapU219Band(freq)) {
        Serial.println("[rf] CC1101 band select timed out");
        rfStop();
        return false;
    }

    g_currentFreq = freq;
    g_rf.enableReceiver();
    g_active = true;
    return true;
}

bool rfReinit(bool start) {
#ifdef RF_MODULE_GDO0
    pinMode(RF_MODULE_GDO0, INPUT);
#endif
    g_inited = false;
    return !start || rfStart();
}

bool rfStop() {
    g_active = false;
    if (!g_inited) return true;
    const int16_t state = g_rf.disableReceiver();
    if (state != RADIOLIB_ERR_NONE) Serial.printf("[rf] RX stop error: %d\n", state);
    return state == RADIOLIB_ERR_NONE;
}

bool rfActive() {
    return g_active;
}

void rfLoop() {
    if (g_active) g_rf.loop();
}

void rfSetFrequency(float mhz) {
    g_currentFreq = mhz;
    if (g_active && rfStop()) rfStart();
}

void rfSetMode(uint8_t) {
    if (g_active && rfStop()) rfStart();
}

float rfCurrentFrequency() {
    return g_currentFreq;
}

void rfSetBeepEnabled(bool enabled) {
    g_beepEnabled = enabled;
}

bool rfBeepEnabled() {
    return g_beepEnabled;
}

uint8_t rfDecodedCount() {
    const char* mode = kModNames[settings().mod];
    portENTER_CRITICAL(&g_reportsLock);
    uint8_t count = 0;
    for (uint8_t i = 0; i < g_decodedN; ++i) {
        if (matchesLiveScan(g_decoded[i], g_currentFreq, mode)) ++count;
    }
    portEXIT_CRITICAL(&g_reportsLock);
    return count;
}

bool rfDecoded(uint8_t index, RfDecoded& report) {
    const char* mode = kModNames[settings().mod];
    portENTER_CRITICAL(&g_reportsLock);
    bool found = false;
    for (uint8_t i = 0; i < g_decodedN; ++i) {
        const auto& candidate = g_decoded[(g_decodedHead + kDecodedMax - 1 - i) % kDecodedMax];
        if (!matchesLiveScan(candidate, g_currentFreq, mode)) continue;
        if (index == 0) {
            report = candidate;
            found = true;
            break;
        }
        --index;
    }
    portEXIT_CRITICAL(&g_reportsLock);
    return found;
}

uint8_t rfRawCount() {
    return g_rawN;
}

const RfRaw* rfRaw(uint8_t index) {
    if (index >= g_rawN) return nullptr;
    int32_t i = static_cast<int32_t>(g_rawHead) - 1 - index;
    i = (i % kRawMax + kRawMax) % kRawMax;
    return &g_raw[static_cast<uint8_t>(i)];
}

uint8_t rfSeenCount() {
    portENTER_CRITICAL(&g_reportsLock);
    const uint8_t count = g_seenCount;
    portEXIT_CRITICAL(&g_reportsLock);
    return count;
}

bool rfSeen(uint8_t index, RfSeen& device) {
    portENTER_CRITICAL(&g_reportsLock);
    const bool found = index < g_seenCount;
    if (found) device = g_seen[g_seenOrder[index]];
    portEXIT_CRITICAL(&g_reportsLock);
    return found;
}

uint8_t rfProtocolCount(bool ook) {
    size_t count = 0;
    const auto* protocols = rtlProtocolTable(ook, count);
    uint8_t enabled = 0;
    for (size_t i = 0; i < count; ++i) {
        if (protocols[i].device->disabled <= 0) ++enabled;
    }
    return enabled;
}

RfProtocol rfProtocol(bool ook, uint8_t index) {
    size_t count = 0;
    const auto* protocols = rtlProtocolTable(ook, count);
    for (size_t i = 0; i < count; ++i) {
        if (protocols[i].device->disabled > 0) continue;
        if (index-- == 0) return {protocols[i].device->name, protocols[i].key};
    }
    return {};
}

RfStats rfStats() {
    RfStats s;
    s.messages = rtl_433_ESP::messageCount;
    s.signals = rtl_433_ESP::totalSignals;
    s.ignored = rtl_433_ESP::ignoredSignals;
    s.unparsed = rtl_433_ESP::unparsedSignals;
    s.currentRssi = rtl_433_ESP::currentRssi;
    s.threshold = rtl_433_ESP::rssiThreshold;
    s.averageRssi = rtl_433_ESP::averageRssi;
    return s;
}

}  // namespace acme433::core
