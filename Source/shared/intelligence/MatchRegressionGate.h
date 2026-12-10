#pragma once
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace skellcore::soundmatch {
// Shared worker-only policy. The caller defines and names the error metrics
// and their tolerances. Different metrics must never share a score scale.
inline constexpr std::uint32_t invalidMatchEvidence = 0x80000000u;
inline constexpr std::size_t maxMatchComponents = 16;

inline std::uint32_t componentRegressions(const double* anchor, const double* trial,
                                          const double* tolerance, std::size_t count) noexcept {
    if (!anchor || !trial || !tolerance || count == 0 || count > maxMatchComponents)
        return invalidMatchEvidence;
    std::uint32_t result = 0;
    for (std::size_t i = 0; i < count; ++i) {
        const auto a=anchor[i], b=trial[i], t=tolerance[i];
        if (!std::isfinite(a) || !std::isfinite(b) || !std::isfinite(t) || a<0. || b<0. || t<0.)
            return invalidMatchEvidence;
        // Compare the actual error increase; no additive tolerance stacking.
        if (b>a && b-a>t) result |= (std::uint32_t{1}<<i);
    }
    return result;
}
}
