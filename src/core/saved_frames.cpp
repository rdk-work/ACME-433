#include "core/saved_frames.h"

#include <ArduinoJson.h>
#include <SD.h>

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <new>
#include <strings.h>
#include <utility>

#include "core/sd_storage.h"
#include "core/tx_spoof.h"

namespace acme433::core {
namespace {

constexpr char kLegacySavedDir[] = "/echo/saved";
constexpr char kLegacyRawDir[] = "/echo/sub";
constexpr size_t kMaxJsonBytes = 8192;
constexpr uint32_t kMaxFrameId = 999999;
constexpr size_t kMaxRawPulses = 4096;
constexpr size_t kRawValuesPerLine = 512;

bool isFrameName(const char* name, const char* ext) {
    const char* dot = strrchr(name, '.');
    return dot && dot != name && strcasecmp(dot + 1, ext) == 0 &&
           strpbrk(name, "/\\:") == nullptr;
}

uint32_t parseFrameName(const char* name, const char* ext) {
    if (!isFrameName(name, ext)) return 0;
    const char* dot = strrchr(name, '.');
    if (dot - name < 7 || (dot[-7] != '_' && dot[-7] != '-')) return 0;
    uint32_t id = 0;
    for (const char* digit = dot - 6; digit != dot; ++digit) {
        if (*digit < '0' || *digit > '9') return 0;
        id = id * 10 + (*digit - '0');
    }
    return id;
}

std::string filenamePart(const char* text, size_t limit) {
    std::string result;
    for (; *text && result.size() < limit; ++text) {
        const char ch = *text;
        if ((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') ||
            (ch >= '0' && ch <= '9') || ch == '-') {
            result += ch;
        } else if (!result.empty() && result.back() != '-') {
            result += '-';
        }
    }
    if (!result.empty() && result.back() == '-') result.pop_back();
    return result;
}

std::string deviceName(const RfDecoded& report) {
    std::string name = filenamePart(report.model, 31);
    if (name.empty()) name = "frame";
    for (const char* key : {"id", "channel", "button"}) {
        for (uint8_t i = 0; i < report.pairCount; ++i) {
            const auto& field = report.pairs[i];
            if (strcmp(field.key, key) != 0 &&
                !(strcmp(key, "channel") == 0 && strcmp(field.key, "ch") == 0)) continue;
            const std::string value = filenamePart(field.val, 12);
            if (!value.empty()) {
                if (key[0] == 'i') name += "_id";
                else if (key[0] == 'c') name += "_ch";
                else name += "_b";
                name += value;
            }
            break;
        }
    }
    return name;
}

const char* baseName(const char* name) {
    const char* slash = strrchr(name, '/');
    return slash ? slash + 1 : name;
}

template <typename Writer>
const char* writeFrameFile(const char* directory, const char* ext, const RfDecoded& report,
                           Writer writer) {
    if ((!SD.exists(kCardRoot) && !SD.mkdir(kCardRoot)) ||
        (!SD.exists(directory) && !SD.mkdir(directory))) return "SD FOLDER ERROR";

    File folder = SD.open(directory);
    if (!folder || !folder.isDirectory()) return "SD FOLDER ERROR";
    uint32_t lastId = 0;
    for (File file = folder.openNextFile(); file; file = folder.openNextFile()) {
        lastId = std::max(lastId, parseFrameName(baseName(file.name()), ext));
    }
    folder.close();
    if (lastId == kMaxFrameId) return "SD FILE LIMIT";

    char suffix[16];
    snprintf(suffix, sizeof(suffix), "_%06lu.%s", static_cast<unsigned long>(lastId + 1), ext);
    const std::string path = std::string(directory) + "/" + deviceName(report) + suffix;
    char temporary[40];
    snprintf(temporary, sizeof(temporary), "%s/.pending.tmp", directory);
    File file = SD.open(temporary, FILE_WRITE);
    if (!file || file.isDirectory()) return "SD OPEN FAILED";
    const bool written = writer(file);
    const size_t bytes = file.position();
    file.flush();
    file.close();
    if (written && bytes) {
        File verify = SD.open(temporary, FILE_READ);
        const bool complete = verify && verify.size() == bytes;
        verify.close();
        if (complete && SD.rename(temporary, path.c_str())) return nullptr;
    }
    SD.remove(temporary);
    return "SD WRITE FAILED";
}

template <size_t N>
bool readText(JsonVariantConst value, char (&output)[N]) {
    const char* text = value.as<const char*>();
    if (!text || strlen(text) >= N) return false;
    strcpy(output, text);
    return true;
}

bool validFrequency(float mhz) {
    return (mhz >= 300.0f && mhz <= 348.0f) ||
           (mhz >= 387.0f && mhz <= 464.0f) ||
           (mhz >= 779.0f && mhz <= 928.0f);
}

const char* frameDirectory(bool sub, bool legacy) {
    if (sub) return legacy ? kLegacyRawDir : kRawFilesDir;
    return legacy ? kLegacySavedDir : kSavedFramesDir;
}

bool listDirectory(bool sub, bool legacy, std::vector<FrameFile>& files) {
    const char* directory = frameDirectory(sub, legacy);
    if (!SD.exists(directory)) return true;
    File folder = SD.open(directory);
    if (!folder || !folder.isDirectory()) return false;
    const char* ext = sub ? "sub" : "json";
    for (File file = folder.openNextFile(); file; file = folder.openNextFile()) {
        if (file.isDirectory()) continue;
        const char* name = baseName(file.name());
        if (!isFrameName(name, ext)) continue;
        FrameFile entry{name, name, parseFrameName(name, ext), legacy};
        if (!sub && entry.sequence && strncmp(name, "frame-", 6) == 0 &&
            file.size() <= kMaxJsonBytes) {
            JsonDocument filter;
            filter["model"] = true;
            JsonDocument document;
            if (!deserializeJson(document, file, DeserializationOption::Filter(filter),
                                 DeserializationOption::NestingLimit(5))) {
                const char* model = document["model"] | "";
                if (*model) entry.label = std::string(model) + "  " + name;
            }
        }
        if (legacy) entry.label.insert(0, "[OLD] ");
        files.push_back(std::move(entry));
    }
    return true;
}

}  // namespace

const char* saveFrame(const RfDecoded& report) {
    if (!validFrequency(report.freq)) return "INVALID FRAME FREQUENCY";
    if (report.pairCount > sizeof(report.pairs) / sizeof(report.pairs[0])) {
        return "TOO MANY FRAME FIELDS";
    }
    JsonDocument document;
    document["version"] = 1;
    document["model"] = report.model;
    document["protocol"] = report.protocol;
    document["modulation"] = report.mod;
    document["frequency_mhz"] = report.freq;
    document["mic"] = report.mic;
    document["rssi"] = report.rssi;
    JsonArray fields = document["fields"].to<JsonArray>();
    for (uint8_t i = 0; i < report.pairCount; ++i) {
        JsonObject field = fields.add<JsonObject>();
        field["key"] = report.pairs[i].key;
        field["value"] = report.pairs[i].val;
    }
    if (document.overflowed()) return "NOT ENOUGH MEMORY";

    return withCard([&] {
        return writeFrameFile(kSavedFramesDir, "json", report, [&](File& file) {
            return serializeJson(document, file) == measureJson(document);
        });
    }, "SAVE AND RX RESUME FAILED");
}

const char* listFrameFiles(bool sub, std::vector<FrameFile>& files) {
    files.clear();
    const char* error = withCard([&]() -> const char* {
        const bool current = listDirectory(sub, false, files);
        const bool legacy = listDirectory(sub, true, files);
        return current && legacy ? nullptr : "SD FOLDER ERROR";
    }, "LIST AND RX RESUME FAILED");
    std::sort(files.begin(), files.end(), [](const FrameFile& a, const FrameFile& b) {
        if (a.legacy != b.legacy) return !a.legacy;
        if (a.sequence != b.sequence) return a.sequence > b.sequence;
        return a.name < b.name;
    });
    return error;
}

const char* loadSavedFrame(const FrameFile& entry, RfDecoded& report) {
    if (!isFrameName(entry.name.c_str(), "json")) return "INVALID FILE NAME";
    return withCard([&]() -> const char* {
        const std::string path = std::string(frameDirectory(false, entry.legacy)) + "/" + entry.name;
        File file = SD.open(path.c_str(), FILE_READ);
        if (!file || file.isDirectory()) return "SD OPEN FAILED";
        if (file.size() > kMaxJsonBytes) return "INVALID FRAME FILE";
        JsonDocument document;
        if (deserializeJson(document, file, DeserializationOption::NestingLimit(5)) ||
            document["version"].as<int>() != 1) return "INVALID FRAME FILE";

        RfDecoded loaded{};
        loaded.freq = document["frequency_mhz"].as<float>();
        loaded.rssi = document["rssi"].as<int16_t>();
        const JsonArrayConst fields = document["fields"].as<JsonArrayConst>();
        if (!validFrequency(loaded.freq) || fields.isNull() ||
            fields.size() > sizeof(loaded.pairs) / sizeof(loaded.pairs[0]) ||
            !readText(document["model"], loaded.model) || !loaded.model[0] ||
            !readText(document["protocol"], loaded.protocol) ||
            !readText(document["modulation"], loaded.mod) ||
            !readText(document["mic"], loaded.mic)) return "INVALID FRAME FILE";

        for (JsonObjectConst field : fields) {
            auto& pair = loaded.pairs[loaded.pairCount++];
            if (!readText(field["key"], pair.key) || !pair.key[0] ||
                !readText(field["value"], pair.val)) return "INVALID FRAME FILE";
        }
        report = loaded;
        return nullptr;
    }, "LOAD AND RX RESUME FAILED");
}

const char* loadSubFrame(const FrameFile& entry, SubFrame& frame) {
    frame = {};
    if (!isFrameName(entry.name.c_str(), "sub")) return "INVALID FILE NAME";
    return withCard([&]() -> const char* {
        const std::string path = std::string(frameDirectory(true, entry.legacy)) + "/" + entry.name;
        File file = SD.open(path.c_str(), FILE_READ);
        if (!file || file.isDirectory()) return "SD OPEN FAILED";
        size_t remaining = file.size();
        if (remaining > 32768) return "SUB FILE TOO LARGE";

        constexpr size_t kLineBytes = kRawValuesPerLine * 7 + 16;
        std::unique_ptr<char[]> line(new (std::nothrow) char[kLineBytes]);
        if (!line) return "NOT ENOUGH MEMORY";
        bool rawFile = false;
        bool version1 = false;
        bool ook = false;
        bool raw = false;
        uint32_t duration = 0;
        SubFrame loaded;
        while (remaining) {
            size_t length = 0;
            while (remaining) {
                const int ch = file.read();
                if (ch < 0) return "SD READ FAILED";
                --remaining;
                if (ch == '\n') break;
                if (ch == 0 || length == kLineBytes - 1) return "INVALID SUB LINE";
                line[length++] = static_cast<char>(ch);
            }
            while (length && strchr(" \t\r", line[length - 1])) {
                --length;
            }
            line[length] = '\0';
            char* key = line.get() + strspn(line.get(), " \t");
            if (!*key || *key == '#') continue;
            char* separator = strchr(key, ':');
            if (!separator) return "INVALID SUB LINE";
            *separator = '\0';
            const char* value = separator + 1 + strspn(separator + 1, " \t");

            if (strcmp(key, "Filetype") == 0) {
                rawFile = strcmp(value, "Flipper SubGhz RAW File") == 0;
            } else if (strcmp(key, "Version") == 0) {
                version1 = strcmp(value, "1") == 0;
            } else if (strcmp(key, "Frequency") == 0) {
                char* end = nullptr;
                errno = 0;
                const unsigned long hz = strtoul(value, &end, 10);
                if (errno || end == value || *end || *value < '0' || *value > '9') {
                    return "INVALID SUB FREQUENCY";
                }
                loaded.freqMhz = static_cast<float>(hz / 1000000.0);
                if (!validFrequency(loaded.freqMhz)) return "INVALID SUB FREQUENCY";
            } else if (strcmp(key, "Preset") == 0) {
                ook = strcmp(value, "FuriHalSubGhzPresetOok270Async") == 0 ||
                      strcmp(value, "FuriHalSubGhzPresetOok650Async") == 0;
            } else if (strcmp(key, "Protocol") == 0) {
                raw = strcmp(value, "RAW") == 0;
            } else if (strcmp(key, "RAW_Data") == 0) {
                size_t count = 0;
                while (*value) {
                    if (++count > kRawValuesPerLine || loaded.pulses.size() >= kMaxRawPulses) {
                        return "TOO MANY RAW PULSES";
                    }
                    char* end = nullptr;
                    errno = 0;
                    const long pulse = strtol(value, &end, 10);
                    if (errno || end == value || (*end && *end != ' ' && *end != '\t') ||
                        pulse < -kMaxOokPulseUs || pulse > kMaxOokPulseUs ||
                        (loaded.pulses.size() % 2 == 0 ? pulse <= 0 : pulse >= 0)) {
                        return "INVALID RAW PULSE";
                    }
                    duration += static_cast<uint32_t>(pulse < 0 ? -pulse : pulse);
                    if (duration > kMaxOokReplayDurationUs) return "RAW SIGNAL OVER 2 S";
                    loaded.pulses.push_back(static_cast<int32_t>(pulse));
                    value = end + strspn(end, " \t");
                }
                if (!count) return "EMPTY RAW DATA LINE";
            }
        }
        if (!rawFile || !version1 || !ook || !raw) return "SUB MUST BE RAW OOK V1";
        if (!loaded.freqMhz || loaded.pulses.empty()) return "INCOMPLETE SUB FILE";
        frame = std::move(loaded);
        return nullptr;
    }, "LOAD AND RX RESUME FAILED");
}

const char* exportFrame(const RfDecoded& report, float freqMhz, const int32_t* pulses, size_t count) {
    if (!validFrequency(freqMhz) || !pulses || !count || count > kMaxRawPulses) {
        return "INVALID RAW FRAME";
    }
    uint32_t duration = 0;
    for (size_t i = 0; i < count; ++i) {
        const int32_t pulse = pulses[i];
        if (pulse < -kMaxOokPulseUs || pulse > kMaxOokPulseUs ||
            (i % 2 == 0 ? pulse <= 0 : pulse >= 0)) return "INVALID RAW FRAME";
        duration += static_cast<uint32_t>(pulse < 0 ? -pulse : pulse);
        if (duration > kMaxOokReplayDurationUs) return "RAW SIGNAL OVER 2 S";
    }
    const unsigned long hz = static_cast<unsigned long>(lround(freqMhz * 1000.0)) * 1000UL;
    return withCard([&] {
        return writeFrameFile(kRawFilesDir, "sub", report, [&](File& file) {
            char header[144];
            const int length = snprintf(header, sizeof(header),
                "Filetype: Flipper SubGhz RAW File\nVersion: 1\nFrequency: %lu\n"
                "Preset: FuriHalSubGhzPresetOok650Async\nProtocol: RAW\n", hz);
            if (length <= 0 || static_cast<size_t>(length) >= sizeof(header) ||
                file.print(header) != static_cast<size_t>(length)) return false;
            for (size_t i = 0; i < count; ++i) {
                if (i % kRawValuesPerLine == 0 &&
                    file.print("RAW_Data:") != sizeof("RAW_Data:") - 1) return false;
                char value[16];
                const int digits = snprintf(value, sizeof(value), " %ld", static_cast<long>(pulses[i]));
                if (digits <= 0 || static_cast<size_t>(digits) >= sizeof(value) ||
                    file.print(value) != static_cast<size_t>(digits)) return false;
                if (((i + 1) % kRawValuesPerLine == 0 || i + 1 == count) &&
                    !file.print('\n')) return false;
            }
            return true;
        });
    }, "EXPORT AND RX RESUME FAILED");
}

}  // namespace acme433::core
