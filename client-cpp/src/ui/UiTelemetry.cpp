#include "ui/UiTelemetry.hpp"

#include <nlohmann/json.hpp>

namespace morgana::ui {

namespace {
bool rectsOverlap(const UiWidgetRect& a, const UiWidgetRect& b) {
    if (a.w <= 0.0f || a.h <= 0.0f || b.w <= 0.0f || b.h <= 0.0f) return false;
    const float ax2 = a.x + a.w;
    const float ay2 = a.y + a.h;
    const float bx2 = b.x + b.w;
    const float by2 = b.y + b.h;
    return a.x < bx2 && ax2 > b.x && a.y < by2 && ay2 > b.y;
}
} // namespace

void UiTelemetryRecorder::beginFrame(int screenW, int screenH) {
    screenW_ = screenW;
    screenH_ = screenH;
    widgets_.clear();
}

void UiTelemetryRecorder::record(const UiWidgetRect& rect) {
    widgets_.push_back(rect);
}

UiAuditReport UiTelemetryRecorder::audit() const {
    UiAuditReport report;
    report.screenW = screenW_;
    report.screenH = screenH_;
    report.widgets = widgets_;

    for (const auto& w : widgets_) {
        if (screenW_ > 0 && screenH_ > 0) {
            if (w.x < -0.5f || w.y < -0.5f || (w.x + w.w) > static_cast<float>(screenW_) + 0.5f || (w.y + w.h) > static_cast<float>(screenH_) + 0.5f) {
                report.offscreenIds.push_back(w.id);
            }
        }
        if (w.textOverflow) {
            report.textOverflows.push_back(w.id);
        }
    }

    for (std::size_t i = 0; i < widgets_.size(); ++i) {
        if (!widgets_[i].interactive) continue;
        for (std::size_t j = i + 1; j < widgets_.size(); ++j) {
            if (!widgets_[j].interactive) continue;
            if (rectsOverlap(widgets_[i], widgets_[j])) {
                report.overlaps.emplace_back(widgets_[i].id, widgets_[j].id);
            }
        }
    }
    return report;
}

std::string UiTelemetryRecorder::toJson() const {
    const UiAuditReport r = audit();
    nlohmann::json jWidgets = nlohmann::json::array();
    for (const auto& w : r.widgets) {
        jWidgets.push_back({
            {"id", w.id},
            {"kind", w.kind},
            {"x", w.x},
            {"y", w.y},
            {"w", w.w},
            {"h", w.h},
            {"interactive", w.interactive},
            {"textOverflow", w.textOverflow}
        });
    }
    nlohmann::json jOverlaps = nlohmann::json::array();
    for (const auto& p : r.overlaps) {
        jOverlaps.push_back({p.first, p.second});
    }
    nlohmann::json root = {
        {"screenW", r.screenW},
        {"screenH", r.screenH},
        {"widgets", jWidgets},
        {"offscreenIds", r.offscreenIds},
        {"overlaps", jOverlaps},
        {"textOverflows", r.textOverflows}
    };
    return root.dump(2);
}

} // namespace morgana::ui
