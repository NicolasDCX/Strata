// Sculpting symmetry (sculpt::Symmetry, StrokeProcessor::begin with symmetry,
// AppController::setSymmetryAxes): a mirrored stroke must give what the stroke
// and its manually mirrored copies give, a stroke on a symmetry plane must not
// apply twice, and a symmetric stroke is one undo step.

#include "Application/AppController.h"
#include "Core/JobSystem.h"
#include "Geometry/ChunkedBvh.h"
#include "Geometry/Icosphere.h"
#include "Sculpt/BrushLibrary.h"
#include "Sculpt/StrokeProcessor.h"
#include "Sculpt/Symmetry.h"
#include "TestUtils.h"

#include <glm/geometric.hpp>
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <tuple>
#include <vector>

using namespace se;
using sculpt::BrushId;
using sculpt::BrushSettings;
using sculpt::Symmetry;
using test::bitwiseEqual;

namespace {

struct Scene {
    explicit Scene(int level) : mesh(geo::makeIcosphere(level)), stroke(mesh, bvh) { bvh.build(mesh); }

    [[nodiscard]] std::vector<glm::vec3> positions() const
    {
        return {mesh.positions().begin(), mesh.positions().end()};
    }

    geo::Mesh mesh;
    geo::ChunkedBvh bvh;
    sculpt::StrokeProcessor stroke;
};

/// Ray parallel to -Z through (x, y): hits the unit sphere near the +Z pole.
geo::Ray rayAt(float x, float y)
{
    return geo::Ray{{x, y, 5.0f}, {0.0f, 0.0f, -1.0f}};
}

geo::Ray mirrorRay(const geo::Ray& ray, const Symmetry& symmetry, u32 mask)
{
    return geo::Ray{symmetry.mirrorPoint(ray.origin, mask), Symmetry::mirrorVector(ray.direction, mask)};
}

/// A short wavy stroke around (x0, y0) .. (x0 + 0.2, y0).
std::vector<geo::Ray> strokeRays(float x0, float y0, int samples = 12)
{
    std::vector<geo::Ray> rays;
    for (int i = 0; i <= samples; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(samples);
        rays.push_back(rayAt(x0 + 0.2f * t, y0 + 0.04f * std::sin(t * 6.0f)));
    }
    return rays;
}

std::optional<sculpt::StrokeDelta> runStroke(Scene& scene, const sculpt::Brush& brush, const BrushSettings& settings,
                                             const std::vector<geo::Ray>& rays, const Symmetry& symmetry = {})
{
    EXPECT_TRUE(scene.stroke.begin(brush, settings, rays.front(), symmetry));
    for (std::size_t i = 1; i < rays.size(); ++i) {
        scene.stroke.update(rays[i]);
    }
    return scene.stroke.end();
}

float maxDifference(const std::vector<glm::vec3>& a, const std::vector<glm::vec3>& b)
{
    float worst = 0.0f;
    for (std::size_t i = 0; i < a.size(); ++i) {
        const glm::vec3 d = glm::abs(a[i] - b[i]);
        worst = std::max({worst, d.x, d.y, d.z});
    }
    return worst;
}

/// For each vertex, the vertex at its mirror image under `mask` (the
/// icosphere is exactly symmetric across the three coordinate planes).
std::vector<u32> mirrorMap(const geo::Mesh& mesh, const Symmetry& symmetry, u32 mask)
{
    std::map<std::tuple<float, float, float>, u32> byPosition;
    const auto positions = mesh.positions();
    for (u32 v = 0; v < mesh.vertexCount(); ++v) {
        byPosition.emplace(std::tuple(positions[v].x, positions[v].y, positions[v].z), v);
    }
    std::vector<u32> map(mesh.vertexCount(), kInvalidIndex);
    for (u32 v = 0; v < mesh.vertexCount(); ++v) {
        const glm::vec3 m = symmetry.mirrorPoint(positions[v], mask);
        const auto it = byPosition.find(std::tuple(m.x, m.y, m.z));
        if (it != byPosition.end()) {
            map[v] = it->second;
        }
    }
    return map;
}

const char* brushName(BrushId id)
{
    switch (id) {
    case BrushId::Draw: return "Draw";
    case BrushId::Smooth: return "Smooth";
    case BrushId::Move: return "Move";
    default: return "Clay";
    }
}

constexpr BrushId kAllBrushes[] = {BrushId::Draw, BrushId::Smooth, BrushId::Move, BrushId::Clay};

} // namespace

TEST(Symmetry, CombinationsAndMirroring)
{
    Symmetry symmetry{.axes = 0, .center = {1.0f, 2.0f, 3.0f}};
    std::array<u32, 8> masks{};
    EXPECT_EQ(symmetry.combinations(masks), 1u);
    EXPECT_EQ(masks[0], 0u);
    symmetry.axes = Symmetry::kX | Symmetry::kZ;
    ASSERT_EQ(symmetry.combinations(masks), 4u);
    EXPECT_EQ((std::array<u32, 4>{masks[0], masks[1], masks[2], masks[3]}), (std::array<u32, 4>{0u, 1u, 4u, 5u}));
    symmetry.axes = Symmetry::kAll;
    EXPECT_EQ(symmetry.combinations(masks), 8u);

    const glm::vec3 p(1.5f, 0.0f, 3.25f);
    EXPECT_EQ(symmetry.mirrorPoint(p, 0), p);
    EXPECT_EQ(symmetry.mirrorPoint(p, Symmetry::kX), glm::vec3(0.5f, 0.0f, 3.25f));
    EXPECT_EQ(symmetry.mirrorPoint(p, Symmetry::kAll), glm::vec3(0.5f, 4.0f, 2.75f));
    EXPECT_EQ(Symmetry::mirrorVector(glm::vec3(1.0f, -2.0f, 3.0f), Symmetry::kY | Symmetry::kZ),
              glm::vec3(1.0f, 2.0f, -3.0f));
}

// The symmetric stroke equals the stroke followed by its manually mirrored
// copies (rays mirrored, no symmetry), for every brush and for 1, 2 and 3
// axes. The stroke stays clear of the planes, so the copies do not interact.
TEST(Symmetry, MatchesManuallyMirroredStrokes)
{
    const sculpt::BrushLibrary brushes;
    const BrushSettings settings{.radius = 0.12f, .strength = 0.6f, .invert = false};
    const std::vector<geo::Ray> rays = strokeRays(0.25f, 0.3f);
    for (const u32 axes : {Symmetry::kX, Symmetry::kX | Symmetry::kY, Symmetry::kAll}) {
        const Symmetry symmetry{.axes = axes, .center = glm::vec3(0.0f)};
        for (const BrushId id : kAllBrushes) {
            SCOPED_TRACE(testing::Message() << brushName(id) << ", axes " << axes);
            const sculpt::Brush& brush = brushes.brush(id);

            Scene symmetric(5);
            const auto delta = runStroke(symmetric, brush, settings, rays, symmetry);
            ASSERT_TRUE(delta.has_value());

            Scene manual(5);
            std::array<u32, 8> masks{};
            const std::size_t count = symmetry.combinations(masks);
            std::size_t manualVertices = 0;
            for (std::size_t i = 0; i < count; ++i) {
                std::vector<geo::Ray> mirrored;
                for (const geo::Ray& ray : rays) {
                    mirrored.push_back(mirrorRay(ray, symmetry, masks[i]));
                }
                const auto copy = runStroke(manual, brush, settings, mirrored);
                ASSERT_TRUE(copy.has_value());
                manualVertices += copy->vertices.size();
            }
            // One undo record holding every copy's vertices.
            EXPECT_EQ(delta->vertices.size(), manualVertices);
            EXPECT_LT(maxDifference(symmetric.positions(), manual.positions()), 1e-5f);
        }
    }
}

// Draw, Clay and Move are mirror-equivariant: with X+Y+Z symmetry the result
// is itself symmetric, vertex for vertex.
TEST(Symmetry, ResultIsMirrorSymmetric)
{
    const sculpt::BrushLibrary brushes;
    const BrushSettings settings{.radius = 0.15f, .strength = 0.7f, .invert = false};
    const Symmetry symmetry{.axes = Symmetry::kAll, .center = glm::vec3(0.0f)};
    for (const BrushId id : {BrushId::Draw, BrushId::Clay, BrushId::Move}) {
        SCOPED_TRACE(brushName(id));
        Scene scene(5);
        std::array<std::vector<u32>, 8> maps;
        for (u32 mask = 1; mask < 8; ++mask) {
            maps[mask] = mirrorMap(scene.mesh, symmetry, mask);
            ASSERT_EQ(std::count(maps[mask].begin(), maps[mask].end(), kInvalidIndex), 0) << "sphere not symmetric";
        }
        ASSERT_TRUE(runStroke(scene, brushes.brush(id), settings, strokeRays(0.2f, 0.25f), symmetry).has_value());
        const std::vector<glm::vec3> after = scene.positions();
        float worst = 0.0f;
        for (u32 mask = 1; mask < 8; ++mask) {
            for (u32 v = 0; v < scene.mesh.vertexCount(); ++v) {
                const glm::vec3 d = glm::abs(after[maps[mask][v]] - symmetry.mirrorPoint(after[v], mask));
                worst = std::max({worst, d.x, d.y, d.z});
            }
        }
        EXPECT_LT(worst, 1e-5f);
    }
}

// A stroke along the symmetry plane: the mirrored dabs coincide with the
// stroke's own and are applied once, so the result is bit for bit the plain
// stroke's (no double application).
TEST(Symmetry, StrokeOnThePlaneAppliesOnce)
{
    const sculpt::BrushLibrary brushes;
    const BrushSettings settings{.radius = 0.15f, .strength = 0.6f, .invert = false};
    std::vector<geo::Ray> rays;
    for (int i = 0; i <= 12; ++i) {
        rays.push_back(rayAt(0.0f, -0.2f + 0.4f * static_cast<float>(i) / 12.0f));
    }
    for (const BrushId id : kAllBrushes) {
        SCOPED_TRACE(brushName(id));
        Scene plain(5);
        Scene symmetric(5);
        const auto plainDelta = runStroke(plain, brushes.brush(id), settings, rays);
        const auto symmetricDelta =
            runStroke(symmetric, brushes.brush(id), settings, rays, Symmetry{.axes = Symmetry::kX, .center = {}});
        ASSERT_TRUE(plainDelta && symmetricDelta);
        EXPECT_EQ(plain.stroke.stats().dabCount, symmetric.stroke.stats().dabCount);
        EXPECT_TRUE(bitwiseEqual(plain.mesh.positions(), symmetric.mesh.positions()));
        EXPECT_TRUE(bitwiseEqual(plain.mesh.normals(), symmetric.mesh.normals()));
        EXPECT_EQ(plainDelta->vertices, symmetricDelta->vertices);
    }
}

// Move grabbed just off the plane: the two grabs overlap. Vertices held by
// both get the sum of the mirrored drags, so those on the plane stay on it,
// and the result stays mirror-symmetric.
TEST(Symmetry, OverlappingMoveGrabsSumTheirDrags)
{
    const sculpt::BrushLibrary brushes;
    const BrushSettings settings{.radius = 0.25f, .strength = 1.0f, .invert = false};
    const Symmetry symmetry{.axes = Symmetry::kX, .center = glm::vec3(0.0f)};
    Scene scene(5);
    const std::vector<u32> map = mirrorMap(scene.mesh, symmetry, Symmetry::kX);
    const std::vector<glm::vec3> before = scene.positions();
    ASSERT_TRUE(scene.stroke.begin(brushes.brush(BrushId::Move), settings, rayAt(0.05f, 0.0f), symmetry));
    scene.stroke.update(rayAt(0.15f, 0.1f));
    scene.stroke.update(rayAt(0.25f, 0.2f));
    ASSERT_TRUE(scene.stroke.end().has_value());

    const std::vector<glm::vec3> after = scene.positions();
    u32 onPlaneMoved = 0;
    float worst = 0.0f;
    for (u32 v = 0; v < scene.mesh.vertexCount(); ++v) {
        if (before[v].x == 0.0f && after[v] != before[v]) {
            EXPECT_EQ(after[v].x, 0.0f);
            ++onPlaneMoved;
        }
        const glm::vec3 d = glm::abs(after[map[v]] - symmetry.mirrorPoint(after[v], Symmetry::kX));
        worst = std::max({worst, d.x, d.y, d.z});
    }
    EXPECT_GT(onPlaneMoved, 0u);
    EXPECT_LT(worst, 1e-5f);
}

// Through the controller: a symmetric stroke is one undo step holding every
// mirrored edit, undo restores the sphere bit for bit, and the result is the
// same with no helper thread and with several.
TEST(Symmetry, ControllerStrokeIsOneUndoStepAtAnyThreadCount)
{
    std::vector<std::vector<glm::vec3>> results;
    for (const int threads : {0, 3}) {
        SCOPED_TRACE(testing::Message() << threads << " helper threads");
        app::AppController controller({.sphereSubdivisions = 5, .jobThreads = threads});
        controller.waitUntilIdle();
        const std::vector<glm::vec3> pristine(controller.mesh().positions().begin(), controller.mesh().positions().end());
        EXPECT_EQ(controller.symmetry().center, glm::vec3(0.0f));
        controller.setSymmetryAxes(Symmetry::kX | Symmetry::kY);
        std::array<glm::vec3, 8> centers{};
        EXPECT_EQ(controller.symmetricCenters(glm::vec3(0.3f, 0.2f, 0.9f), centers), 4u);
        EXPECT_EQ(centers[3], glm::vec3(-0.3f, -0.2f, 0.9f));

        for (const BrushId id : kAllBrushes) {
            controller.setActiveBrush(id);
            controller.setRadius(0.15f);
            ASSERT_TRUE(controller.beginStroke(rayAt(0.25f, 0.3f)));
            for (int i = 1; i <= 10; ++i) {
                controller.updateStroke(rayAt(0.25f + 0.02f * static_cast<float>(i), 0.3f));
            }
            controller.endStroke();
        }
        controller.waitUntilIdle();
        EXPECT_EQ(controller.undoCount(), 4u);

        // Every quadrant of the last stroke is in its undo record.
        const auto vertices = controller.history().undoVertices();
        std::array<bool, 4> quadrants{};
        const auto positions = controller.mesh().positions();
        for (const u32 v : vertices) {
            quadrants[(positions[v].x < 0.0f ? 1 : 0) + (positions[v].y < 0.0f ? 2 : 0)] = true;
        }
        EXPECT_EQ(quadrants, (std::array<bool, 4>{true, true, true, true}));
        results.emplace_back(positions.begin(), positions.end());

        for (int i = 0; i < 4; ++i) {
            controller.undo();
        }
        controller.waitUntilIdle();
        EXPECT_EQ(controller.undoCount(), 0u);
        EXPECT_TRUE(bitwiseEqual(controller.mesh().positions(), pristine));
    }
    EXPECT_TRUE(bitwiseEqual(results[0], results[1])) << "threaded result differs from serial";
}
