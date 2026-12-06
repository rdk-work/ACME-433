/*
 * ACME-433 - splash screen.
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "ui/screen.h"

namespace acme433::ui {

class SplashScreen final : public Screen {
public:
    void enter() override;
    void update() override;

private:
    static constexpr uint32_t kMinShownMs = 2500;
    static constexpr uint32_t kMaxShownMs = 4000;

    uint32_t m_shownAt = 0;
};

}  // namespace acme433::ui
