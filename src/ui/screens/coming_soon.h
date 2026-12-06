/*
 * ACME-433 - placeholder for unreleased tools.
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "ui/screen.h"

namespace acme433::ui {

class ComingSoonScreen final : public Screen {
public:
    explicit ComingSoonScreen(const char* name) : m_name(name) {}
    void enter() override;
    void update() override;

private:
    const char* m_name;
};

}  // namespace acme433::ui
