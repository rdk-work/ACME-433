/*
 * ACME-433 - screen framework.
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <Arduino.h>

namespace acme433::ui {

class Screen {
public:
    virtual ~Screen() = default;

    virtual void enter() {}
    virtual void update() = 0;
    virtual void exit() {}

protected:
    void requestExit() { m_pop = true; }

private:
    friend class ScreenManager;
    bool m_pop = false;
};

class ScreenManager {
public:
    static constexpr uint8_t kMaxDepth = 8;

    // Takes ownership of the screen; popped screens are deleted.
    void push(Screen* screen) {
        if (m_depth >= kMaxDepth) {
            delete screen;
            return;
        }
        m_stack[m_depth++] = screen;
        screen->enter();
    }

    void replace(Screen* screen) {
        if (m_depth == 0) {
            push(screen);
            return;
        }
        m_stack[m_depth - 1]->exit();
        delete m_stack[m_depth - 1];
        m_stack[m_depth - 1] = screen;
        screen->enter();
    }

    void pop() {
        if (m_depth == 0) return;
        m_stack[--m_depth]->exit();
        delete m_stack[m_depth];
    }

    void update() {
        if (m_depth == 0) return;
        Screen* top = m_stack[m_depth - 1];
        top->update();
        if (top->m_pop) pop();
    }

    Screen* top() { return m_depth ? m_stack[m_depth - 1] : nullptr; }
    uint8_t depth() const { return m_depth; }

private:
    Screen* m_stack[kMaxDepth] = {};
    uint8_t m_depth = 0;
};

inline ScreenManager& screens() {
    static ScreenManager inst;
    return inst;
}

}  // namespace acme433::ui
