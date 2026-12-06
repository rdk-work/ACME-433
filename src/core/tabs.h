/*
 * ACME-433 - home dashboard sections.
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <cstdint>

namespace acme433::core {

enum class Tab : uint8_t {
    kScan = 0,
    kLibrary,
    kProtocols,
    kSettings,
    kCount,
};

const char* tabName(Tab tab);

}  // namespace acme433::core
