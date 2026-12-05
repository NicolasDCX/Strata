#pragma once

#include "Core/Types.h"

#include <glm/vec3.hpp>

#include <array>
#include <cstddef>

namespace se::sculpt {

/// Sculpting symmetry: every stroke is mirrored across the chosen axis planes
/// through `center` (the mesh centre). Bit 0 of `axes` mirrors across the plane
/// x = center.x, bit 1 across y = center.y, bit 2 across z = center.z. With
/// several axes on, every combination is applied: X+Y gives 4 dabs, X+Y+Z 8.
struct Symmetry {
    static constexpr u32 kX = 1u;
    static constexpr u32 kY = 2u;
    static constexpr u32 kZ = 4u;
    static constexpr u32 kAll = kX | kY | kZ;

    u32 axes = 0;              ///< kX | kY | kZ
    glm::vec3 center{0.0f};    ///< a point on every symmetry plane

    [[nodiscard]] bool enabled() const noexcept { return (axes & kAll) != 0; }

    /// Mirror combinations to apply, in a fixed order: the identity (0) first,
    /// then every non-empty subset of `axes` in increasing bit order. Returns
    /// how many of `out` are filled (1, 2, 4 or 8).
    [[nodiscard]] std::size_t combinations(std::array<u32, 8>& out) const noexcept
    {
        std::size_t count = 0;
        for (u32 mask = 0; mask < 8; ++mask) {
            if ((mask & ~axes) == 0) {
                out[count++] = mask;
            }
        }
        return count;
    }

    /// `point` reflected across the planes of `mask` (exact: one subtraction per axis).
    [[nodiscard]] glm::vec3 mirrorPoint(const glm::vec3& point, u32 mask) const noexcept
    {
        glm::vec3 result = point;
        for (int axis = 0; axis < 3; ++axis) {
            if ((mask >> axis) & 1u) {
                result[axis] = 2.0f * center[axis] - point[axis];
            }
        }
        return result;
    }

    /// A direction (normal, drag delta) reflected by `mask`: the mirrored axes negated.
    [[nodiscard]] static glm::vec3 mirrorVector(const glm::vec3& vector, u32 mask) noexcept
    {
        return {(mask & kX) ? -vector.x : vector.x, (mask & kY) ? -vector.y : vector.y,
                (mask & kZ) ? -vector.z : vector.z};
    }
};

/// Two mirrored brush centres closer than this fraction of the radius are one
/// dab: a stroke on (or very near) a symmetry plane is applied once, not twice.
inline constexpr float kSymmetryMergeFraction = 0.05f;

} // namespace se::sculpt
