/*
 * ACME-433 - home dashboard sections.
 * SPDX-License-Identifier: MIT
 */

#include "core/tabs.h"

namespace acme433::core {

const char* tabName(Tab tab) {
    switch (tab) {
        case Tab::kScan:
            return "Scan";
        case Tab::kLibrary:
            return "Library";
        case Tab::kProtocols:
            return "Protocols";
        case Tab::kSettings:
            return "Settings";
        default:
            return "?";
    }
}

}  // namespace acme433::core
