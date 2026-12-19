#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace radiancefx::captionLayout
{
constexpr float gap = 1.5f;
constexpr float padding = 2.0f;

struct Extents { int left = 0, right = 0; };

// The marker is inline, outside the centered natural-width caption.
// Reserve asymmetrical space so that the extra marker does not shift the name.
inline Extents naturalExtents(float caption, float marker, bool markerRight,
                             int minimumHalf = 0) noexcept
{
    const int plain = static_cast<int>(std::ceil(caption * 0.5f + padding));
    const int marked = static_cast<int>(std::ceil(caption * 0.5f + gap + marker + padding));
    return { std::max(minimumHalf, markerRight ? plain : marked),
             std::max(minimumHalf, markerRight ? marked : plain) };
}

inline float markerCentre(float captionCentre, float captionAdvance,
                          float markerAdvance, bool markerRight) noexcept
{
    const float offset = captionAdvance * 0.5f + gap + markerAdvance * 0.5f;
    return captionCentre + (markerRight ? offset : -offset);
}

inline void include(Extents& dest, Extents src) noexcept
{
    dest.left = std::max(dest.left, src.left);
    dest.right = std::max(dest.right, src.right);
}

// Keep existing knob centres whenever possible; move left only enough to
// reserve the true uncompressed header and rotary footprint of every column.
template <std::size_t N>
std::array<int, N> packFromRight(const std::array<int, N>& nominal,
    const std::array<Extents, N>& extents, int rightEdge) noexcept
{
    std::array<int, N> centres{};
    for (std::size_t i = N; i-- > 0;)
    {
        centres[i] = std::min(nominal[i], rightEdge - extents[i].right);
        rightEdge = centres[i] - extents[i].left;
    }
    return centres;
}
// Uniform pitch for dense grids: measure the widest neighbouring column
// footprints, then use that same pitch for every pair. Anchor at the right
// so a shared lower row stays aligned without moving the quality menus.
template <std::size_t N>
std::array<int, N> equidistantFromRight(int nominalLastCentre, int minimumPitch,
    const std::array<Extents, N>& extents, int rightEdge) noexcept
{
    static_assert(N > 0, "The grid must contain at least one column.");
    int pitch = minimumPitch;
    for (std::size_t i = 1; i < N; ++i)
        pitch = std::max(pitch, extents[i - 1].right + extents[i].left);
    const int lastCentre = std::min(nominalLastCentre, rightEdge - std::max((minimumPitch + 1) / 2, extents.back().right));
    std::array<int, N> centres{};
    for (std::size_t i = 0; i < N; ++i)
        centres[i] = lastCentre - static_cast<int>(N - 1 - i) * pitch;
    return centres;
}
}
