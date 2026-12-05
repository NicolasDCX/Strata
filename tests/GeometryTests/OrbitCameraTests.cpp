// OrbitCamera orientation math, tested without a GPU: the axis views behind the
// editor's 1 / 3 / 7 hotkeys (Ctrl for the opposite side) and orbiting on from
// them, including straight down and straight up.

#include "Renderer/OrbitCamera.h"

#include <gtest/gtest.h>

#include <glm/ext/matrix_transform.hpp>
#include <glm/geometric.hpp>
#include <glm/vec4.hpp>

#include <cmath>

using namespace se;
using AxisView = render::OrbitCamera::AxisView;

namespace {

constexpr float kEps = 1e-5f;

void expectNear(const glm::vec3& actual, const glm::vec3& expected, float eps = kEps)
{
    EXPECT_NEAR(actual.x, expected.x, eps) << "y " << actual.y << " z " << actual.z;
    EXPECT_NEAR(actual.y, expected.y, eps) << "x " << actual.x << " z " << actual.z;
    EXPECT_NEAR(actual.z, expected.z, eps) << "x " << actual.x << " y " << actual.y;
}

void expectOrthonormal(const render::OrbitCamera& camera)
{
    EXPECT_NEAR(glm::length(camera.forward()), 1.0f, kEps);
    EXPECT_NEAR(glm::length(camera.right()), 1.0f, kEps);
    EXPECT_NEAR(glm::length(camera.up()), 1.0f, kEps);
    EXPECT_NEAR(glm::dot(camera.forward(), camera.right()), 0.0f, kEps);
    EXPECT_NEAR(glm::dot(camera.forward(), camera.up()), 0.0f, kEps);
    EXPECT_NEAR(glm::dot(camera.right(), camera.up()), 0.0f, kEps);
}

render::OrbitCamera offAxisCamera()
{
    render::OrbitCamera camera;
    camera.set(glm::vec3(0.3f, -0.2f, 0.5f), 2.75f, 0.9f, -0.4f);
    return camera;
}

struct Expected {
    AxisView view;
    glm::vec3 forward;
    glm::vec3 right;
    glm::vec3 up;
};

// World: +Y up, the model's front faces +Z. Top view has the front at the
// bottom of the screen, bottom view at the top (as in Blender).
const Expected kExpected[] = {
    {AxisView::Front, {0, 0, -1}, {1, 0, 0}, {0, 1, 0}},
    {AxisView::Back, {0, 0, 1}, {-1, 0, 0}, {0, 1, 0}},
    {AxisView::Right, {-1, 0, 0}, {0, 0, -1}, {0, 1, 0}},
    {AxisView::Left, {1, 0, 0}, {0, 0, 1}, {0, 1, 0}},
    {AxisView::Top, {0, -1, 0}, {1, 0, 0}, {0, 0, -1}},
    {AxisView::Bottom, {0, 1, 0}, {1, 0, 0}, {0, 0, 1}},
};

} // namespace

TEST(OrbitCamera, AxisViewsLookAlongTheAxisAndKeepTargetAndDistance)
{
    for (const Expected& expected : kExpected) {
        SCOPED_TRACE(static_cast<int>(expected.view));
        render::OrbitCamera camera = offAxisCamera();
        const glm::vec3 target = camera.target();
        const float distance = camera.distance();
        camera.snapTo(expected.view);

        expectNear(camera.target(), target);
        EXPECT_FLOAT_EQ(camera.distance(), distance);
        expectNear(camera.forward(), expected.forward);
        expectNear(camera.right(), expected.right);
        expectNear(camera.up(), expected.up);
        expectOrthonormal(camera);
        expectNear(camera.eye(), target - expected.forward * distance, 1e-4f);

        // The view matrix puts the target straight ahead and right/up on +X/+Y.
        const glm::mat4 view = camera.view();
        const glm::vec3 targetView(view * glm::vec4(target, 1.0f));
        expectNear(targetView, glm::vec3(0.0f, 0.0f, -distance), 1e-4f);
        expectNear(glm::vec3(view * glm::vec4(expected.right, 0.0f)), glm::vec3(1, 0, 0));
        expectNear(glm::vec3(view * glm::vec4(expected.up, 0.0f)), glm::vec3(0, 1, 0));

        // The centre pick ray looks along the axis; the top-centre one leans up.
        const geo::Ray centre = camera.screenRay(400.0f, 300.0f, 800.0f, 600.0f);
        expectNear(centre.direction, expected.forward);
        const geo::Ray top = camera.screenRay(400.0f, 0.0f, 800.0f, 600.0f);
        EXPECT_GT(glm::dot(top.direction, expected.up), 0.3f);
    }
}

TEST(OrbitCamera, BasisMatchesWorldUpLookAtAwayFromThePoles)
{
    // Regression: for every pitch short of straight up/down the yaw-derived
    // basis equals the old construction from a fixed +Y world up.
    for (float yaw = -7.0f; yaw <= 7.0f; yaw += 0.37f) {
        for (float pitch = -1.5f; pitch <= 1.5f; pitch += 0.21f) {
            render::OrbitCamera camera;
            camera.set(glm::vec3(0.1f, 0.2f, -0.3f), 3.0f, yaw, pitch);
            const glm::vec3 forward = glm::normalize(camera.target() - camera.eye());
            const glm::vec3 right = glm::normalize(glm::cross(forward, glm::vec3(0, 1, 0)));
            expectNear(camera.forward(), forward, 1e-4f);
            expectNear(camera.right(), right, 1e-4f);
            expectNear(camera.up(), glm::cross(right, forward), 1e-4f);
            const glm::mat4 expected = glm::lookAt(camera.eye(), camera.target(), glm::vec3(0, 1, 0));
            const glm::mat4 actual = camera.view();
            for (int c = 0; c < 4; ++c) {
                for (int r = 0; r < 4; ++r) {
                    EXPECT_NEAR(actual[c][r], expected[c][r], 1e-4f);
                }
            }
        }
    }
}

TEST(OrbitCamera, OrbitingFromTopAndBottomIsSmooth)
{
    for (const AxisView pole : {AxisView::Top, AxisView::Bottom}) {
        SCOPED_TRACE(static_cast<int>(pole));
        render::OrbitCamera camera = offAxisCamera();
        camera.snapTo(pole);
        const glm::vec3 target = camera.target();
        const float distance = camera.distance();

        // Small drags in every direction, including further over the pole
        // (clamped), never jump the view: forward and up change little per
        // step and the screen never turns upside down.
        const float drags[][2] = {{0, -3}, {0, 3},  {3, 0},  {-3, 0}, {2, 2},  {-2, -2},
                                  {0, 30}, {0, -30}, {40, 0}, {0, 3},  {0, -3}, {5, 5}};
        for (int round = 0; round < 40; ++round) {
            for (const auto& drag : drags) {
                const glm::vec3 forwardBefore = camera.forward();
                const glm::vec3 upBefore = camera.up();
                const glm::vec3 rightBefore = camera.right();
                camera.orbit(drag[0], drag[1]);
                const float pixels = std::abs(drag[0]) + std::abs(drag[1]);
                // 0.008 rad per pixel; cos of the largest allowed turn.
                const float minDot = std::cos(pixels * 0.008f * 1.01f) - 1e-5f;
                EXPECT_GE(glm::dot(forwardBefore, camera.forward()), minDot);
                EXPECT_GE(glm::dot(upBefore, camera.up()), minDot);
                EXPECT_GE(glm::dot(rightBefore, camera.right()), minDot);
                EXPECT_LE(std::abs(camera.pitch()), 1.5707964f);
                expectOrthonormal(camera);
                expectNear(camera.target(), target);
                EXPECT_FLOAT_EQ(camera.distance(), distance);
            }
        }
    }
}

TEST(OrbitCamera, SnappingThenOrbitingContinuesFromTheSnappedAngles)
{
    render::OrbitCamera camera = offAxisCamera();
    camera.snapTo(AxisView::Right);
    camera.orbit(-10.0f, 5.0f); // drag left spins the camera right, drag down raises it
    EXPECT_NEAR(camera.yaw(), 1.5707964f + 0.08f, 1e-5f);
    EXPECT_NEAR(camera.pitch(), 0.04f, 1e-5f);

    camera.snapTo(AxisView::Top);
    camera.orbit(0.0f, -25.0f); // down from straight above, towards the front
    EXPECT_NEAR(camera.yaw(), 0.0f, 1e-6f);
    EXPECT_NEAR(camera.pitch(), 1.5707964f - 0.2f, 1e-5f);
    EXPECT_GT(camera.eye().z, camera.target().z); // eye moved over the front (+Z)
}
