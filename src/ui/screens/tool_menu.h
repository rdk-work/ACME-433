/*
 * ACME-433 - lists of tools for the home tiles.
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "core/tabs.h"
#include "ui/screen.h"

namespace acme433::ui {

class ToolMenuScreen final : public Screen {
public:
    explicit ToolMenuScreen(core::Tab tab) : m_tab(tab) {}

    void enter() override;
    void update() override;

private:
    void move(int direction);
    void render() const;

    core::Tab m_tab;
    uint8_t m_selected = 0;
    uint32_t m_repeatAt = 0;
    bool m_childOpen = false;
};

}  // namespace acme433::ui
