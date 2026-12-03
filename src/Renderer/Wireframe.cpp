#include "Renderer.hpp"
#include <algorithm>
#include <cmath>

namespace hybriddisplay::rendering {

void drawClippedLine(display::Viewport& viewport, const Camera& camera, const math::Vec3& view0, const math::Vec3& view1, const graphics::Colour& colour) {
        
    float nearPlane = camera.getNearPlane();
    float depth0 = -view0.z;
    float depth1 = -view1.z;

    // Entirely behind near plane
    if (depth0 < nearPlane && depth1 < nearPlane)
        return;

    math::Vec3 a = view0;
    math::Vec3 b = view1;

    // Clip A against near plane
    if (depth0 < nearPlane) {
        float t = (nearPlane - depth0) / (depth1 - depth0);
        a = view0 + (view1 - view0) * t;
    }

    // Clip B against near plane
    if (depth1 < nearPlane) {
        float t = (nearPlane - depth0) / (depth1 - depth0);
        b = view0 + (view1 - view0) * t;
    }
    const float areaWidth = static_cast<float>(viewport.areaBounds.right - viewport.areaBounds.left);
    const float areaHeight = static_cast<float>(viewport.areaBounds.bottom - viewport.areaBounds.top);
    const float areaLeft = static_cast<float>(viewport.areaBounds.left);
    const float areaTop = static_cast<float>(viewport.areaBounds.top);

    math::Vec3 projectedA = camera.projectView(a, areaWidth, areaHeight);
    math::Vec3 projectedB = camera.projectView(b, areaWidth, areaHeight);
    projectedA.x += areaLeft;
    projectedA.y += areaTop;
    projectedB.x += areaLeft;
    projectedB.y += areaTop;
    Renderer::drawLine(viewport, projectedA, projectedB, colour);
}


bool Renderer::clipLineToBounds(const display::Viewport& viewport, math::Vec3& p0, math::Vec3& p1)
{
    const float left = static_cast<float>(viewport.tileBounds.left);
    const float top = static_cast<float>(viewport.tileBounds.top);
    const float right = static_cast<float>(viewport.tileBounds.right) - 1.0f;
    const float bottom = static_cast<float>(viewport.tileBounds.bottom) - 1.0f;

    if (right < left || bottom < top)
        return false;

    const float dx = p1.x - p0.x;
    const float dy = p1.y - p0.y;
    float entry = 0.0f;
    float exit = 1.0f;

    const auto clipAxis = [&](float start, float delta, float minimum, float maximum) {
        if (delta == 0.0f)
            return start >= minimum && start <= maximum;

        float axisEntry = (minimum - start) / delta;
        float axisExit = (maximum - start) / delta;
        if (axisEntry > axisExit)
            std::swap(axisEntry, axisExit);

        entry = std::max(entry, axisEntry);
        exit = std::min(exit, axisExit);
        return entry <= exit;
    };

    if (!clipAxis(p0.x, dx, left, right) || !clipAxis(p0.y, dy, top, bottom))
        return false;

    const math::Vec3 start = p0;
    p0 = start + (p1 - start) * entry;
    p1 = start + (p1 - start) * exit;
    return true;
}


void Renderer::wireframeScene(std::vector<display::Viewport>& viewports, const Camera& camera, const RenderScene& scene)
{
    const float nearPlane = camera.getNearPlane();

    const auto drawViewport = [&](display::Viewport& viewport) {
        for (const geometry::Triangle& triangle : scene.triangles) {
            const math::Vec3& a = *triangle.v0.position;
            const math::Vec3& b = *triangle.v1.position;
            const math::Vec3& c = *triangle.v2.position;
            const float depthA = -a.z;
            const float depthB = -b.z;
            const float depthC = -c.z;
            const bool allInFront =
                depthA >= nearPlane && depthB >= nearPlane && depthC >= nearPlane;

            if (!allInFront && depthA < nearPlane && depthB < nearPlane && depthC < nearPlane)
                continue;
            if (allInFront && viewport.triangleOutside(camera.getFocalLength(), a, b, c))
                continue;

            drawClippedLine(viewport, camera, a, b, graphics::COLOUR_MAGENTA);
            drawClippedLine(viewport, camera, b, c, graphics::COLOUR_MAGENTA);
            drawClippedLine(viewport, camera, c, a, graphics::COLOUR_MAGENTA);
        }
    };

    for (display::Viewport& viewport : viewports) {
        if (pool)
            pool->add([&, viewportPtr = &viewport]() { drawViewport(*viewportPtr); });
        else
            drawViewport(viewport);
    }
    if (pool)
        pool->wait();
}

};