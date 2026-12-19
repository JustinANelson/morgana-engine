#pragma once

#include <string>
#include <utility>
#include <vector>

namespace morgana::ui {

struct UiWidgetRect {
    std::string id;
    std::string kind;
    float x = 0.0f;
    float y = 0.0f;
    float w = 0.0f;
    float h = 0.0f;
    bool interactive = false;
    bool textOverflow = false;
};

struct UiAuditReport {
    int screenW = 0;
    int screenH = 0;
    std::vector<UiWidgetRect> widgets;
    std::vector<std::string> offscreenIds;
    std::vector<std::pair<std::string, std::string>> overlaps;
    std::vector<std::string> textOverflows;
};

/**
 * Lightweight per-frame UI layout recorder and overlap/clipping auditor for closed-loop visual QA.
 * Zero SDL dependency so it compiles and tests inside morgana_core.
 */
class UiTelemetryRecorder {
public:
    void beginFrame(int screenW, int screenH);
    void record(const UiWidgetRect& rect);
    UiAuditReport audit() const;
    std::string toJson() const;
    const std::vector<UiWidgetRect>& widgets() const { return widgets_; }

private:
    int screenW_ = 0;
    int screenH_ = 0;
    std::vector<UiWidgetRect> widgets_;
};

} // namespace morgana::ui
