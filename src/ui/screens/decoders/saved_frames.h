#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "core/saved_frames.h"
#include "ui/screen.h"

namespace acme433::ui {

class SavedFramesScreen final : public Screen {
public:
    explicit SavedFramesScreen(bool sub = false) : m_sub(sub) {}

    void enter() override;
    void update() override;

private:
    void render();
    void refresh();
    void updateSubPreview();

    std::vector<core::FrameFile> m_files;
    core::SubFrame m_subFrame;
    char m_txStatus[48] = {};
    size_t m_selection = 0;
    size_t m_top = 0;
    const char* m_status = nullptr;
    bool m_detailOpen = false;
    bool m_sub;
    bool m_preview = false;
};

}  // namespace acme433::ui
