#include "Sculpt/Brushes/ClayBrush.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>

namespace se::sculpt {

namespace {

/// Vertices per block of the area sums. Each block sums its own vertices in
/// list order and the blocks are added in order, so the result does not
/// depend on the number of threads.
constexpr std::size_t kAreaBlock = 4096;
/// Dabs with fewer vertices sum their blocks on the calling thread.
constexpr std::size_t kParallelAreaMinVertices = 16384;

} // namespace

float ClayBrush::falloff(float normalizedDistance) noexcept
{
    if (normalizedDistance >= 1.0f) {
        return 0.0f;
    }
    if (normalizedDistance <= kHardness) {
        return 1.0f;
    }
    const float q = 1.0f - (normalizedDistance - kHardness) / (1.0f - kHardness);
    return q * q * (3.0f - 2.0f * q);
}

void ClayBrush::apply(const DabContext& ctx) const
{
    const std::size_t count = ctx.vertices.size();
    if (count == 0 || ctx.radius <= 0.0f) {
        return;
    }
    const float strength = std::clamp(ctx.strength, 0.0f, 1.0f);
    const float invRadius = 1.0f / ctx.radius;
    const float areaLimit = kAreaRadius * kAreaRadius;
    const float normalLimit = kNormalRadius * kNormalRadius;

    // Area under the brush: per block, the sum of positions inside the area
    // radius (xyz in points, count in scalars) and of normals inside the
    // normal radius (vectors).
    const std::size_t blocks = (count + kAreaBlock - 1) / kAreaBlock;
    ctx.scratch.points.assign(blocks, glm::vec3(0.0f));
    ctx.scratch.vectors.assign(blocks, glm::vec3(0.0f));
    ctx.scratch.scalars.assign(blocks, 0.0f);
    const auto normals = ctx.mesh.normals();
    const auto sumBlocks = [&](std::size_t firstBlock, std::size_t lastBlock) {
        for (std::size_t b = firstBlock; b < lastBlock; ++b) {
            glm::vec3 positionSum(0.0f);
            glm::vec3 normalSum(0.0f);
            float inside = 0.0f;
            const std::size_t end = std::min(count, (b + 1) * kAreaBlock);
            for (std::size_t i = b * kAreaBlock; i < end; ++i) {
                const u32 vertex = ctx.vertices[i];
                const glm::vec3 p = ctx.positions[vertex];
                const glm::vec3 offset = (p - ctx.center) * invRadius;
                const float d2 = glm::dot(offset, offset);
                if (d2 < areaLimit) {
                    positionSum += p;
                    inside += 1.0f;
                }
                if (d2 < normalLimit) {
                    normalSum += normals[vertex];
                }
            }
            ctx.scratch.points[b] = positionSum;
            ctx.scratch.vectors[b] = normalSum;
            ctx.scratch.scalars[b] = inside;
        }
    };
    if (count >= kParallelAreaMinVertices) {
        core::parallelFor(ctx.jobs, blocks, 1, sumBlocks);
    } else {
        sumBlocks(0, blocks);
    }
    glm::vec3 positionSum(0.0f);
    glm::vec3 normalSum(0.0f);
    float inside = 0.0f;
    for (std::size_t b = 0; b < blocks; ++b) {
        positionSum += ctx.scratch.points[b];
        normalSum += ctx.scratch.vectors[b];
        inside += ctx.scratch.scalars[b];
    }
    const glm::vec3 areaCenter = inside > 0.0f ? positionSum / inside : ctx.center;
    const float normalLength = glm::length(normalSum);
    const glm::vec3 areaNormal = normalLength > 1e-12f ? normalSum / normalLength : ctx.normal;

    // The plane, above the area (below it when inverted).
    const glm::vec3 planePoint = areaCenter + areaNormal * (ctx.direction * kPlaneOffset * ctx.radius);
    const float gain = strength * kGainPerDab;
    core::parallelFor(ctx.jobs, count, kBrushParallelGrain, [&](std::size_t begin, std::size_t end) {
        for (std::size_t i = begin; i < end; ++i) {
            const u32 vertex = ctx.vertices[i];
            const glm::vec3 p = ctx.positions[vertex];
            const float distance = glm::length(p - ctx.center) * invRadius;
            const float fade = std::min(1.0f, gain * falloff(distance));
            if (fade <= 0.0f) {
                continue;
            }
            // Towards the closest point of the plane.
            const float toPlane = glm::dot(planePoint - p, areaNormal);
            ctx.positions[vertex] = p + areaNormal * (toPlane * fade);
        }
    });
}

} // namespace se::sculpt
