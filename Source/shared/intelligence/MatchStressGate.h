#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <initializer_list>

namespace skellcore::soundmatch {
// Worker-only safety veto. Factory creates a fresh stateful renderer for each
// pass. Sample peaks are a conservative proxy, not oversampled true peaks.
inline constexpr float matchStressGain = 1.995262315f; // +6 dB
inline constexpr float matchSampleCeiling = .870963590f; // -1.2 dBFS

template<class Factory>
bool referenceStressSafe(const float* stereo, std::size_t frames, Factory&& factory,
                         const std::atomic<bool>* cancel = nullptr) {
    if (!stereo || !frames || frames > 3840001u) return false;
    for (float gain : {1.f, matchStressGain}) {
        if (cancel && cancel->load(std::memory_order_relaxed)) return false;
        auto renderer = factory();
        for (std::size_t i = 0; i < frames; ++i) {
            if ((i & 2047u) == 0 && cancel && cancel->load(std::memory_order_relaxed)) return false;
            const float l = stereo[2*i]*gain, r = stereo[2*i+1]*gain;
            if (!std::isfinite(l) || !std::isfinite(r)) return false;
            const auto v = renderer(l,r);
            if (!std::isfinite(v[0]) || !std::isfinite(v[1]) ||
                std::max(std::abs(v[0]),std::abs(v[1])) > matchSampleCeiling) return false;
        }
    }
    return !(cancel && cancel->load(std::memory_order_relaxed));
}
}
