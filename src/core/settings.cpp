/*
 * ACME-433 - user settings persisted to /acme/config.cfg on the SD card.
 *
 * The config file is a small key=value text file:
 *
 *   freq=433.92
 *   dim=30
 *   off=60
 *
 * Values are stored as concrete values (seconds), so the option lists
 * can grow without invalidating saved settings. If the SD is missing
 * or the file is unreadable, defaults are used and changes stay in
 * memory.
 *
 * SPDX-License-Identifier: MIT
 */

#include "core/settings.h"

#include <SD.h>
#include <SPI.h>
#include <cerrno>
#include <cctype>
#include <cstdlib>
#include <cstring>

#include "core/sd_storage.h"

// Owned by the rtl_433_ESP library: `SPIClass newSPI(FSPI)` at file
// scope, compiled when RF_MODULE_SCK/MISO/MOSI/CS are defined. We
// share that one instance so the FSPI bus is initialized exactly once
// and both SD and the CC1101 transceiver use the same bus lock. It is
// created before main() and outlives everything.
extern SPIClass newSPI;

namespace acme433::core {
namespace {

constexpr char kConfigPath[] = "/acme/config.cfg";
constexpr char kConfigBackupPath[] = "/acme/config.bak";
constexpr char kConfigTempPath[] = "/acme/config.tmp";
constexpr char kLegacyConfigPath[] = "/echo.cfg";
constexpr size_t kMaxConfigBytes = 512;

inline constexpr uint8_t pin_sck = 40;
inline constexpr uint8_t pin_mosi = 14;
inline constexpr uint8_t pin_miso = 39;
inline constexpr uint8_t pin_cs = 12;

Settings g_settings;
bool     g_sdReady = false;
bool     g_loaded = false;

char* trim(char* text) {
    while (isspace(static_cast<unsigned char>(*text))) ++text;
    char* end = text + strlen(text);
    while (end > text && isspace(static_cast<unsigned char>(end[-1]))) --end;
    *end = '\0';
    return text;
}

bool readTimer(const char* value, uint8_t& index) {
    char* end = nullptr;
    errno = 0;
    const long seconds = strtol(value, &end, 10);
    if (errno || end == value || *end) return false;
    for (uint8_t i = 0; i < kDimCount; ++i) {
        if (kDimOptions[i] != seconds) continue;
        index = i;
        return true;
    }
    return false;
}

bool readSettings(const char* path, Settings& settings, bool complete) {
    File file = SD.open(path, FILE_READ);
    if (!file || file.isDirectory()) return false;
    const size_t size = file.size();
    if (size == 0 || size > kMaxConfigBytes) return false;
    char buffer[kMaxConfigBytes + 1];
    if (file.read(reinterpret_cast<uint8_t*>(buffer), size) != size) return false;
    buffer[size] = '\0';

    Settings candidate;
    bool freq = false, mod = false, dim = false, off = false;
    char* state = nullptr;
    for (char* line = strtok_r(buffer, "\n", &state); line; line = strtok_r(nullptr, "\n", &state)) {
        char* equals = strchr(line, '=');
        if (!equals) continue;
        *equals = '\0';
        const char* key = trim(line);
        const char* value = trim(equals + 1);
        if (strcmp(key, "freq") == 0) {
            for (uint8_t i = 0; i < kFreqCount; ++i) {
                if (strcmp(value, kFreqKeys[i]) != 0) continue;
                candidate.freq = i;
                freq = true;
                break;
            }
        } else if (strcmp(key, "mod") == 0) {
            for (uint8_t i = 0; i < kModCount; ++i) {
                if (strcmp(value, kModKeys[i]) != 0) continue;
                candidate.mod = i;
                mod = true;
                break;
            }
        } else if (strcmp(key, "dim") == 0) {
            dim = readTimer(value, candidate.dim);
        } else if (strcmp(key, "off") == 0) {
            off = readTimer(value, candidate.off);
        }
    }
    const bool usable = complete ? freq && mod && dim && off : freq || mod || dim || off;
    if (usable) settings = candidate;
    return usable;
}

// SD.begin() keeps a pointer to the SPIClass, so it must outlive the
// config I/O. The rtl_433_ESP library owns the shared FSPI instance
// (see the extern above).
void ensureLoaded() {
    if (g_loaded) return;
    g_loaded = true;

    newSPI.begin(pin_sck, pin_miso, pin_mosi, pin_cs);
    g_sdReady = SD.begin(pin_cs, newSPI, 25000000u);
    Serial.printf("[cfg] SD %s\n", g_sdReady ? "OK" : "missing");
    if (!g_sdReady) return;
    if (readSettings(kConfigPath, g_settings, true)) return;
    if (readSettings(kConfigBackupPath, g_settings, true)) return;
    readSettings(kLegacyConfigPath, g_settings, false);
}

const char* persist() {
    return withCard([]() -> const char* {
        if (!SD.exists(kCardRoot) && !SD.mkdir(kCardRoot)) return "SD FOLDER ERROR";

        char text[96];
        const int length = snprintf(text, sizeof(text), "freq=%s\nmod=%s\ndim=%u\noff=%u\n",
                                    kFreqKeys[g_settings.freq], kModKeys[g_settings.mod],
                                    static_cast<unsigned>(kDimOptions[g_settings.dim]),
                                    static_cast<unsigned>(kDimOptions[g_settings.off]));
        if (length <= 0 || static_cast<size_t>(length) >= sizeof(text)) return "SETTINGS WRITE FAILED";

        File file = SD.open(kConfigTempPath, FILE_WRITE);
        if (!file || file.isDirectory()) return "SETTINGS OPEN FAILED";
        const size_t bytes = file.print(text);
        file.flush();
        file.close();
        File verify = SD.open(kConfigTempPath, FILE_READ);
        char saved[sizeof(text)];
        const bool written = bytes == static_cast<size_t>(length) && verify &&
                             verify.size() == bytes &&
                             verify.read(reinterpret_cast<uint8_t*>(saved), bytes) == bytes &&
                             memcmp(text, saved, bytes) == 0;
        verify.close();
        if (!written) return "SETTINGS WRITE FAILED";

        if (SD.exists(kConfigPath)) {
            Settings previous;
            if (readSettings(kConfigPath, previous, true)) {
                if ((SD.exists(kConfigBackupPath) && !SD.remove(kConfigBackupPath)) ||
                    !SD.rename(kConfigPath, kConfigBackupPath)) return "SETTINGS BACKUP FAILED";
            } else if (!SD.remove(kConfigPath)) {
                return "SETTINGS REPLACE FAILED";
            }
        }
        if (!SD.rename(kConfigTempPath, kConfigPath)) return "SETTINGS WRITE FAILED";
        return nullptr;
    }, "SETTINGS SAVE AND RX RESUME FAILED");
}

const char* changeSetting(uint8_t& value, uint8_t replacement, uint8_t count) {
    if (replacement >= count) return "INVALID SETTING";
    value = replacement;
    // Saving again also allows a previous write failure to be retried.
    return persist();
}

}  // namespace

const Settings& settings() {
    ensureLoaded();
    return g_settings;
}

bool sdReady() {
    ensureLoaded();
    return g_sdReady;
}

const char* setFreq(uint8_t index) {
    ensureLoaded();
    return changeSetting(g_settings.freq, index, kFreqCount);
}

const char* setMod(uint8_t index) {
    ensureLoaded();
    return changeSetting(g_settings.mod, index, kModCount);
}

const char* setDim(uint8_t index) {
    ensureLoaded();
    return changeSetting(g_settings.dim, index, kDimCount);
}

const char* setOff(uint8_t index) {
    ensureLoaded();
    return changeSetting(g_settings.off, index, kDimCount);
}

}  // namespace acme433::core
