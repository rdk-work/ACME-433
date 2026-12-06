#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string>
#include <vector>

#include "core/rf.h"

namespace acme433::core {

struct FrameFile {
    std::string name;
    std::string label;
    uint32_t sequence;
    bool legacy;
};

struct SubFrame {
    float freqMhz = 0;
    std::vector<int32_t> pulses;
};

const char* saveFrame(const RfDecoded& report);
const char* listFrameFiles(bool sub, std::vector<FrameFile>& files);
const char* loadSavedFrame(const FrameFile& entry, RfDecoded& report);
const char* loadSubFrame(const FrameFile& entry, SubFrame& frame);
const char* exportFrame(const RfDecoded& report, float freqMhz, const int32_t* pulses, size_t count);

}  // namespace acme433::core
