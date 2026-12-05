#pragma once

#include "Sculpt/Brush.h"

namespace se::sculpt {

/// Builds up the surface like layers of clay; inverted (Ctrl) it carves.
///
/// Modelled on Blender's standard Clay brush (not Clay Strips) and calibrated
/// against Blender 5.3's essentials Clay preset driven through its interactive
/// stroke path (see the README, "Clay brush"):
///
/// - Each dab finds the area under the brush: the average position of the
///   vertices within kAreaRadius of the centre and the average normal within
///   kNormalRadius.
/// - It places a plane kPlaneOffset radii above that area (below, inverted).
/// - Every vertex moves part of the way towards the plane, by the strength and
///   a falloff that is flat out to kHardness of the radius and then eases to
///   zero (Blender's "Smooth" curve with hardness 0.65).
///
/// Moving towards a plane rather than along a fixed offset is what makes it
/// behave like clay: a hollow is far from the plane and fills first, a bump
/// already near the plane rises less than its surroundings and is absorbed
/// into the layer, and nothing can rise past the plane, so repeated passes
/// over one spot stack flat layers instead of growing a narrow ridge or spike.
class ClayBrush final : public Brush {
public:
    /// Plane height above the area centre, as a fraction of the radius
    /// (Blender: 0.25 plus the Clay preset's plane offset 0.4).
    static constexpr float kPlaneOffset = 0.65f;
    /// Fraction of the radius inside which the falloff is 1 (Blender's hardness).
    static constexpr float kHardness = 0.65f;
    /// Radius of the area whose average position anchors the plane, as a
    /// fraction of the brush radius (Blender's area_radius_factor).
    static constexpr float kAreaRadius = 0.5f;
    /// Radius of the area whose average normal orients the plane, as a
    /// fraction of the brush radius (Blender's normal_radius_factor).
    static constexpr float kNormalRadius = 0.75f;
    /// Distance between dabs as a fraction of the radius. Finer than the
    /// default quarter radius: the falloff's shoulder is only 0.35 radii wide,
    /// and stamping it every quarter radius leaves a visible ripple across
    /// the stroke (normals wobbling by about 0.6 degrees). Blender spaces its
    /// Clay dabs 0.06 radii apart.
    static constexpr float kSpacing = 0.10f;
    /// Part of the distance to the plane covered by one dab at strength 1
    /// where the falloff is 1. Proportional to kSpacing, so a pass lays down
    /// the same layer whatever the spacing; set to match the layer Blender's
    /// Clay lays down per pass at the same strength (about 0.14 radii at
    /// strength 0.3).
    static constexpr float kGainPerDab = 0.105f * kSpacing / 0.25f;

    /// Falloff by distance from the brush centre over the radius, in [0, 1].
    [[nodiscard]] static float falloff(float normalizedDistance) noexcept;

    [[nodiscard]] std::string_view name() const noexcept override { return "Clay"; }
    [[nodiscard]] StrokeMode mode() const noexcept override { return StrokeMode::Dabs; }
    [[nodiscard]] float dabSpacing() const noexcept override { return kSpacing; }
    void apply(const DabContext& ctx) const override;
};

} // namespace se::sculpt
