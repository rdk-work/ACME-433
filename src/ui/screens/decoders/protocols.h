/* SPDX-License-Identifier: MIT */
#pragma once

#include "ui/screen.h"

namespace acme433::ui {

class ProtocolsScreen final : public Screen {
public:
    explicit ProtocolsScreen(bool ook) : m_ook(ook) {}
    void enter() override;
    void update() override;

private:
    void render() const;

    bool m_ook;
    uint8_t m_count = 0;
    uint8_t m_selected = 0;
    uint8_t m_top = 0;
    uint32_t m_nextDraw = 0;
};

}  // namespace acme433::ui
