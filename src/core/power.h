/*
 * ACME-433 - backlight power management.
 * SPDX-License-Identifier: MIT
 */

#pragma once

namespace acme433::core {

// Called every loop: dims the backlight after the configured idle time
// and switches it fully off (burn-in prevention). Any key wakes it.
void powerUpdate();
void powerKeepAwake();

}  // namespace acme433::core
