/*
 * ACME-433 - retro home menu.
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "core/tabs.h"
#include "ui/screen.h"

namespace acme433::ui {

class MenuScreen final : public Screen {
public:
    void enter() override;
    void update() override;

private:
    void render();
    void openSelected();

    bool      m_childOpen = false;
    core::Tab m_tab = core::Tab::kScan;
    uint32_t  m_lastRender = 0;
};

}  // namespace acme433::ui
