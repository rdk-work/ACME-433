/*
 * ACME-433 - LIVE SCAN: live rtl_433 decode feed.
 *
 * One full-size card per decoded report - model, protocol, RSSI meter
 * and payload chips. UP/DOWN flips between entries (newest first),
 * ENTER opens the shown report's detail view, BACK stops the
 * receiver.
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <cstdint>

#include "ui/screen.h"

namespace acme433::ui {

class LiveDecodeScreen final : public Screen {
public:
    void enter() override;
    void update() override;
    void exit() override;

private:
    void     render();
    uint32_t m_lastRender = 0;
    int32_t  m_lastSignals = 0;
    uint32_t m_lastSignalAt = 0;
    uint8_t  m_sel = 0;
    uint32_t m_repeatAt = 0;
};

}  // namespace acme433::ui
