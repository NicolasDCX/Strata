#pragma once

#include "Sculpt/Brush.h"

namespace se::sculpt {

/// Smooths the surface under the brush: softens detail much smaller than the
/// brush (bumps, dab marks, noise) while keeping the larger form. Calibrated
/// against Blender 5.3's Smooth brush (essentials preset, strength 0.7) on a
/// ridge with small bumps (see the README, "Smooth brush"): one pass removes
/// about two thirds of the bumps and keeps about 93% of the ridge.
///
/// The reach of the filter is a fixed fraction of the brush radius
/// (kKernelFraction), so it behaves the same whatever the triangle count:
///
/// - Dense region: edge-neighbour averaging only reaches a few edges, which on a
///   dense mesh is a tiny distance. Here the brush filters on a grid: vertices
///   are binned into cells kKernelFraction radii wide, and each vertex moves
///   along the locally averaged normal towards the locally averaged surface.
///   One Laplacian pass then removes the remaining fine noise.
/// - Sparse region (fewer than kDenseVerticesPerCell vertices per cell): the
///   cells would be too sparse to average, so the brush uses Laplacian
///   relaxation (each vertex towards the average of its edge neighbours). The
///   reach of one pass grows with the edge length, and the vertices per cell
///   measure (cell / edge length) squared, so the number of passes is
///   proportional to the vertices per cell: the same reach as the grid filter.
///
/// Known limitations: smoothing slowly flattens curvature (a sphere shrinks a
/// little under repeated passes), and the dense-mode filter averages in space,
/// so two surfaces closer together than a cell can influence each other when
/// they face the same way.
class SmoothBrush final : public Brush {
public:
    /// Upper bound on the Laplacian passes of one dab at strength 1 in sparse
    /// regions (the bound scales with the strength).
    static constexpr int kMaxPassesPerDab = 4;
    /// Kernel cell size of the dense-mode filter, as a fraction of the brush
    /// radius. Features much narrower than about two cells are removed;
    /// broader ones are kept. (Formerly 0.3, which also flattened forms half
    /// as wide as the brush: a ridge lost 56% of its height in one pass.)
    static constexpr float kKernelFraction = 0.1f;
    /// Dense mode: part of the way to the filtered surface covered by one
    /// dab, per unit of strength (capped at 1).
    static constexpr float kKernelAmountPerStrength = 1.0f;
    /// Sparse mode: Laplacian passes per dab, per unit of strength and per
    /// vertex in an average occupied cell (capped at kMaxPassesPerDab).
    /// Calibrated so 82K triangles smooth like the dense meshes.
    static constexpr float kSparsePassesPerCellVertex = 0.55f;
    /// Average vertices per occupied kernel cell from which a region counts as
    /// dense. Below it a dab falls back to Laplacian passes, whose reach is a
    /// few edges rather than a fraction of the radius, so it smooths much less.
    /// At 12 (the former value) the default mesh sat on the switch at the
    /// editor's radii and smoothed about half as much per pass as denser
    /// meshes; the quadratic kernel stays clean down to about 3 per cell.
    static constexpr float kDenseVerticesPerCell = 4.0f;
    /// With helper threads, dabs of at least this many vertices bin them in
    /// parallel: each cell still sums its vertices in the order of the list.
    static constexpr std::size_t kParallelBinMinVertices = 32768;
    /// Vertices per block of the parallel binning (one cell histogram each).
    static constexpr std::size_t kBinBlock = 16384;
    /// Bin in parallel when allowed (default). Off: always the serial loop.
    /// Same results bit for bit; a process-wide switch for tests and benchmarks.
    static void setParallelBinning(bool enabled) noexcept;
    [[nodiscard]] static bool parallelBinning() noexcept;
    /// Dense-mode blend of the cell averages. On (default): quadratic B-spline
    /// weights over the 3x3x3 nearest cells, continuous in value and slope.
    /// Off: the former trilinear blend of the 2x2x2 nearest cells, whose slope
    /// jumps on every plane through cell centres; on a curved surface each cell
    /// then becomes a shallow pillow with a crease along its border, and as the
    /// grid follows the dab centre, a stroke stacks those creases into angular
    /// bands. A process-wide switch for comparisons.
    static void setQuadraticKernel(bool enabled) noexcept;
    [[nodiscard]] static bool quadraticKernel() noexcept;
    /// Average vertices per occupied kernel cell from which a dab uses the
    /// dense-mode filter (default kDenseVerticesPerCell). A process-wide
    /// switch for comparisons.
    static void setDenseThreshold(float verticesPerCell) noexcept;
    [[nodiscard]] static float denseThreshold() noexcept;
    /// Overrides kKernelFraction, kKernelAmountPerStrength and
    /// kSparsePassesPerCellVertex. A process-wide switch for calibration runs.
    static void setTuning(float kernelFraction, float kernelAmountPerStrength, float sparsePassesPerCellVertex) noexcept;

    [[nodiscard]] std::string_view name() const noexcept override { return "Smooth"; }
    [[nodiscard]] StrokeMode mode() const noexcept override { return StrokeMode::Dabs; }
    void apply(const DabContext& ctx) const override;

    /// Profiling: wall time of each stage, summed over the dabs since
    /// resetSteps(): clear the grid, bin the vertices, count occupied cells,
    /// kernel targets, kernel commit, Laplacian targets, Laplacian commit.
    /// Written by the applying thread only.
    struct Steps {
        double ms[7] = {};
        u64 calls = 0;
        u64 denseCalls = 0;
        u64 laplacianPasses = 0;
        u64 parallelBins = 0;
    };
    [[nodiscard]] static Steps steps() noexcept;
    static void resetSteps() noexcept;
};

} // namespace se::sculpt
