/*
 * ACME-433 - SEEN DEVICES: session device log.
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <cstdint>

#include "ui/screen.h"

namespace acme433::ui {

class SeenDevicesScreen final : public Screen {
public:
    void enter() override;
    void update() override;
    void exit() override;

private:
    void     render();
    uint32_t m_lastRender = 0;
    uint8_t  m_sel = 0;
    uint8_t  m_top = 0;
    uint32_t m_repeatAt = 0;
};

}  // namespace acme433::ui
