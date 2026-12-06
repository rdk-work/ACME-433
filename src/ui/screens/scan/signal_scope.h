/*
 * ACME-433 - SIGNAL SCOPE: live RSSI strip chart.
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <cstdint>

#include "ui/screen.h"

namespace acme433::ui {

class SignalScopeScreen final : public Screen {
public:
    void enter() override;
    void update() override;
    void exit() override;

private:
    void     render();
    uint32_t m_lastRender = 0;
    uint8_t  m_head = 0;
    int16_t  m_samples[240];
};

}  // namespace acme433::ui