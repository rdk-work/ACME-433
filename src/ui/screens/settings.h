/*
 * ACME-433 - settings screen.
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "ui/draw.h"
#include "ui/screen.h"

namespace acme433::ui {

class SettingsScreen final : public Screen {
public:
    void enter() override;
    void exit() override;
    void update() override;

private:
    void render();
    void cycleRow(int32_t delta);

    uint8_t  m_row = 0;
    uint32_t m_lastRepeat = 0;
    const char* m_saveError = nullptr;
};

}  // namespace acme433::ui
