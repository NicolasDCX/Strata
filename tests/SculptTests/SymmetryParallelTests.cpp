// Symmetric strokes must give bit-identical results with and without helper
// threads, including where mirrored dabs overlap near the planes. Footprints
// are above the parallel grains, so every parallel path runs (slow suite).

#include "Core/JobSystem.h"
#include "Geometry/ChunkedBvh.h"
#include "Geometry/Icosphere.h"
#include "Sculpt/BrushLibrary.h"
#include "Sculpt/StrokeProcessor.h"
#include "Sculpt/Symmetry.h"
#include "TestUtils.h"

#include <gtest/gtest.h>

#include <cmath>
#include <optional>

using namespace se;
using sculpt::BrushId;
using sculpt::BrushSettings;
using sculpt::Symmetry;
using test::bitwiseEqual;

namespace {

struct Scene {
    Scene(int level, core::JobSystem* jobs) : mesh(geo::makeIcosphere(level)), stroke(mesh, bvh)
    {
        bvh.build(mesh);
        if (jobs != nullptr) {
            stroke.setJobSystem(jobs);
            stroke.setParallelGather(true);
            stroke.setParallelMarking(true);
            stroke.setParallelRegion(true);
            stroke.setOverlapPrepare(true);
            stroke.setOverlapRegion(true);
        }
    }

    geo::Mesh mesh;
    geo::ChunkedBvh bvh;
    sculpt::StrokeProcessor stroke;
};

geo::Ray rayAt(float x, float y)
{
    return geo::Ray{{x, y, 5.0f}, {0.0f, 0.0f, -1.0f}};
}

/// Crosses the x = 0 and y = 0 planes, so mirrored dabs overlap.
std::optional<sculpt::StrokeDelta> runStroke(Scene& scene, const sculpt::Brush& brush, const BrushSettings& settings,
                                             const Symmetry& symmetry)
{
    EXPECT_TRUE(scene.stroke.begin(brush, settings, rayAt(-0.1f, 0.15f), symmetry));
    for (int i = 1; i <= 8; ++i) {
        const float t = static_cast<float>(i) / 8.0f;
        scene.stroke.update(rayAt(-0.1f + 0.35f * t, 0.15f - 0.2f * t + 0.03f * std::sin(t * 6.0f)));
    }
    EXPECT_GT(scene.stroke.stats().maxDabVertexCount, sculpt::StrokeProcessor::kOverlapPrepareMinVertices);
    return scene.stroke.end();
}

} // namespace

TEST(SymmetryParallel, ThreadedMatchesSerialBitForBit)
{
    const sculpt::BrushLibrary brushes;
    core::JobSystem jobs(5);
    const Symmetry symmetry{.axes = Symmetry::kAll, .center = glm::vec3(0.0f)};
    for (const BrushId id : {BrushId::Draw, BrushId::Smooth, BrushId::Move, BrushId::Clay}) {
        SCOPED_TRACE(static_cast<int>(id));
        const BrushSettings settings{.radius = 0.65f, .strength = 0.5f, .invert = false};
        Scene serial(7, nullptr);
        Scene parallel(7, &jobs);
        const auto serialDelta = runStroke(serial, brushes.brush(id), settings, symmetry);
        const auto parallelDelta = runStroke(parallel, brushes.brush(id), settings, symmetry);
        ASSERT_TRUE(serialDelta && parallelDelta);
        EXPECT_EQ(serial.stroke.stats().dabCount, parallel.stroke.stats().dabCount);
        EXPECT_TRUE(bitwiseEqual(serial.mesh.positions(), parallel.mesh.positions())) << "positions differ";
        EXPECT_TRUE(bitwiseEqual(serial.mesh.normals(), parallel.mesh.normals())) << "normals differ";
        EXPECT_EQ(serialDelta->vertices, parallelDelta->vertices);
        EXPECT_TRUE(bitwiseEqual(serialDelta->before, parallelDelta->before));
        EXPECT_TRUE(bitwiseEqual(serialDelta->after, parallelDelta->after));
    }
}
