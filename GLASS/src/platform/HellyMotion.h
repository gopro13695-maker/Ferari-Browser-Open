#pragma once
#include "platform/Draw.h"

namespace glass::ui {
// Authored coral character animations; the enum order is the resource order.
enum class HellyState { idle, thinking, navigate, success, error };

class HellyMotion {
    static constexpr UINT frameSize_=96, columns_=12, rows_=15, frameCount_=180;
    static constexpr unsigned fps_=30;
    Bitmap idle_, activity_, fallback_, next_, last_, from_, mono_;
    HellyState cached_=HellyState::idle, showing_=HellyState::idle;
    bool triedIdle_{}, triedActivity_{}, triedFallback_{}, hasShown_{}, transitioning_{};
    bool decode(HellyState, Bitmap&);
    const Bitmap* atlas(HellyState);
    bool tile(const Bitmap&, unsigned, Bitmap&);
public:
    // Loads the idle atlas first; other states are loaded when requested.
    // Only idle and most recent activity atlases are retained together.
    bool load();
    // elapsed is milliseconds since state entered. Honors reduced motion.
    void draw(Canvas&, FRect, HellyState, ULONGLONG elapsed, bool motion);
    // Independent inline render of the same authored frames, without changing
    // the coral character transition state. Pass the current activity state
    // to share its already-decoded atlas. The dark variant remains achromatic.
    void drawMonochrome(Canvas&, FRect, HellyState, ULONGLONG elapsed, bool motion, bool dark);
};
} // namespace glass::ui
