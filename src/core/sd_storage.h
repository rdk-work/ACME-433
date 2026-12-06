#pragma once

#include <SD.h>

#include "core/rf.h"
#include "core/settings.h"

namespace acme433::core {

inline constexpr char kCardRoot[] = "/acme";
inline constexpr char kSavedFramesDir[] = "/acme/saved";
inline constexpr char kRawFilesDir[] = "/acme/sub";

// Use on the UI task. All files must close before control returns to the radio.
template <typename Operation>
const char* withCard(Operation operation, const char* combinedError) {
    const bool resume = rfActive();
    if (!rfStop()) return "COULD NOT STOP RX";
    const char* error = sdReady() ? operation() : "SD UNAVAILABLE";
    if (resume && !rfStart()) return error ? combinedError : "RX RESUME FAILED";
    return error;
}

}  // namespace acme433::core
