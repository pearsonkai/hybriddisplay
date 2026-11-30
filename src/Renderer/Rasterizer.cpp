#include "Renderer.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <deque>
#include <limits>

namespace hybriddisplay::rendering {

namespace {

float shadowAmount(const math::Vec3& viewPosition, const math::Vec3& viewNormal, const Camera& viewCamera, const Camera& shadowCamera, const graphics::Image<float>& shadowDepth) {
    const graphics::Resolution mapSize = shadowDepth.size;
    if (mapSize.width == 0 || mapSize.height == 0 ||
        shadowDepth.data.size() < static_cast<size_t>(mapSize.width) * mapSize.height) {
        return 0.0f;
    }

    const float aspect = shadowCamera.getAspect();
    if (!std::isfinite(aspect) || aspect <= 0.0f) {
        return 0.0f;
    }


    uint32_t viewWidth = mapSize.width;
    uint32_t viewHeight = mapSize.height;
    if (static_cast<float>(mapSize.width) / mapSize.height > aspect) {
        viewWidth = std::min(
            mapSize.width,
            std::max(1u, static_cast<uint32_t>(std::floor(mapSize.height * aspect)))
        );
    } else {
        viewHeight = std::min(
            mapSize.height,
            std::max(1u, static_cast<uint32_t>(std::floor(mapSize.width / aspect)))
        );
    }

    const uint32_t viewLeft = (mapSize.width - viewWidth) / 2;
    const uint32_t viewTop = (mapSize.height - viewHeight) / 2;
    const math::Vec3 worldPosition =
        viewCamera.getTransform().applyRotation(viewPosition) + viewCamera.getPosition();
    const math::Transform& shadowTransform = shadowCamera.getTransform();
    const math::Vec3 shadowViewPosition = shadowTransform.applyInverseRotation(
        worldPosition - shadowCamera.getPosition()
    );
    const float depth = -shadowViewPosition.z;
    if (!std::isfinite(depth) ||
        depth < shadowCamera.getNearPlane() ||
        depth > shadowCamera.getFarPlane()) {
        return 0.0f;
    }

    const math::Vec3 projected = shadowCamera.projectView(
        shadowViewPosition,
        static_cast<float>(viewWidth),
        static_cast<float>(viewHeight)
    );
    if (!std::isfinite(projected.x) || !std::isfinite(projected.y)) {
        return 0.0f;
    }

    const float sampleX = projected.x + viewLeft;
    const float sampleY = projected.y + viewTop;
    if (sampleX < viewLeft || sampleX >= viewLeft + viewWidth ||
        sampleY < viewTop || sampleY >= viewTop + viewHeight) {
        return 0.0f;
    }

    const math::Vec3 worldNormal = viewCamera.getTransform().applyRotation(viewNormal).normalize();
    const math::Vec3 toLight = (shadowCamera.getPosition() - worldPosition).normalize();
    const float normalLightDot = std::clamp(std::abs(worldNormal.dot(toLight)), 0.1f, 1.0f);
    const float slope = std::sqrt(1.0f - normalLightDot * normalLightDot) / normalLightDot;
    const float fovRadians = shadowCamera.getFov() * 3.14159265359f / 180.0f;
    const float texelWorldSize = 2.0f * depth * std::tan(fovRadians * 0.5f) / static_cast<float>(viewHeight);

    const float bias = std::max(0.00067f, texelWorldSize * (1.0f + std::min(slope, 2.0f)));
    const int32_t centerX = static_cast<int32_t>(std::floor(sampleX));
    const int32_t centerY = static_cast<int32_t>(std::floor(sampleY));
    uint32_t shadowedSamples = 0;
    constexpr uint32_t sampleCount = 9;
    for (int32_t offsetY = -1; offsetY <= 1; ++offsetY) {
        for (int32_t offsetX = -1; offsetX <= 1; ++offsetX) {
            const int32_t x = centerX + offsetX;
            const int32_t y = centerY + offsetY;
            if (x < static_cast<int32_t>(viewLeft) ||
                x >= static_cast<int32_t>(viewLeft + viewWidth) ||
                y < static_cast<int32_t>(viewTop) ||
                y >= static_cast<int32_t>(viewTop + viewHeight)) {
                continue;
            }

            const float closestDepth = shadowDepth.get(
                static_cast<uint32_t>(x),
                static_cast<uint32_t>(y)
            );
            if (std::isfinite(closestDepth) &&
                closestDepth != std::numeric_limits<float>::max() &&
                depth > closestDepth + bias) {
                ++shadowedSamples;
            }
        }
    }

    return static_cast<float>(shadowedSamples) / sampleCount;
}

}

void clipPolygon(
    std::array<geometry::Vertex, 8>& polygon,
    size_t& count,
    const math::Vec3& planeNormal,
    float planeOffset,
    std::deque<math::Vec3>& positions,
    std::deque<math::Vec3>& normals,
    std::deque<math::Vec3>& texcoords
)
{
    if (count == 0) {
        return;
    }

    std::array<geometry::Vertex, 8> clippedPolygon{};
    size_t clippedCount = 0;
    size_t previousIndex = count - 1;
    float previousValue = polygon[previousIndex].position->dot(planeNormal) + planeOffset;
    bool previousInside = previousValue >= 0.0f;

    for (size_t currentIndex = 0; currentIndex < count; ++currentIndex) {
        const float currentValue = polygon[currentIndex].position->dot(planeNormal) + planeOffset;
        const bool currentInside = currentValue >= 0.0f;

        if (previousInside != currentInside) {
            const float t = previousValue / (previousValue - currentValue);
            if (t > 0.0f && t < 1.0f) {
                const geometry::Vertex& start = polygon[previousIndex];
                const geometry::Vertex& end = polygon[currentIndex];
                positions.push_back(*start.position + (*end.position - *start.position) * t);
                normals.push_back(*start.normal + (*end.normal - *start.normal) * t);
                texcoords.push_back(*start.uv + (*end.uv - *start.uv) * t);
                clippedPolygon[clippedCount++] = {
                    &positions.back(), &normals.back(), &texcoords.back()
                };
            }
        }
        if (currentInside)
            clippedPolygon[clippedCount++] = polygon[currentIndex];

        previousIndex = currentIndex;
        previousValue = currentValue;
        previousInside = currentInside;
    }

    polygon = clippedPolygon;
    count = clippedCount;
}

void Renderer::drawTriangle(
    display::Viewport& viewport,
    const geometry::Triangle& tri,
    const Camera& camera,
    const Camera* shadowCamera,
    const graphics::Image<float>* shadowDepth
)
{
    const graphics::Material* mat = tri.material;
    if (viewport.tileBounds.left >= viewport.tileBounds.right || viewport.tileBounds.top >= viewport.tileBounds.bottom) {
        return;
    }
    
    std::array<geometry::Vertex, 8> polygon{};
    polygon[0] = tri.v0;
    polygon[1] = tri.v1;
    polygon[2] = tri.v2;
    std::deque<math::Vec3> clippedPositions, clippedNormals, clippedTexcoords;
    size_t count = 3;
    const float nearPlane = camera.getNearPlane();
    const float inverseFocalLength = 1.0f / camera.getFocalLength();
    const float aspect = camera.getAspect();
    const uint32_t areaWidth = viewport.areaBounds.right - viewport.areaBounds.left;
    const uint32_t areaHeight = viewport.areaBounds.bottom - viewport.areaBounds.top;
    if (areaWidth == 0 || areaHeight == 0 || !std::isfinite(aspect) || aspect <= 0.0f) {
        return;
    }

    uint32_t aspectWidth = areaWidth;
    uint32_t aspectHeight = areaHeight;
    if (static_cast<float>(areaWidth) / areaHeight > aspect) {
        aspectWidth = std::min(
            areaWidth,
            std::max(1u, static_cast<uint32_t>(std::floor(areaHeight * aspect)))
        );
    } else {
        aspectHeight = std::min(
            areaHeight,
            std::max(1u, static_cast<uint32_t>(std::floor(areaWidth / aspect)))
        );
    }

    const uint32_t aspectLeft = viewport.areaBounds.left + (areaWidth - aspectWidth) / 2;
    const uint32_t aspectTop = viewport.areaBounds.top + (areaHeight - aspectHeight) / 2;
    const uint32_t aspectRight = aspectLeft + aspectWidth;
    const uint32_t aspectBottom = aspectTop + aspectHeight;
    const float width = static_cast<float>(aspectWidth);
    const float height = static_cast<float>(aspectBottom - aspectTop);
    if (width == 0.0f || height == 0.0f) {
        return;
    }
    const float horizontalClip = aspect * inverseFocalLength;

    const graphics::Resolution resolution = viewport.resolution();
    const uint32_t clipLeft = std::max(viewport.tileBounds.left, aspectLeft);
    const uint32_t clipTop = std::max(viewport.tileBounds.top, aspectTop);
    const uint32_t clipRight = std::min({viewport.tileBounds.right, aspectRight, resolution.width});
    const uint32_t clipBottom = std::min({viewport.tileBounds.bottom, aspectBottom, resolution.height});
    if (clipLeft >= clipRight || clipTop >= clipBottom) {
        return;
    }

    clipPolygon(polygon, count, math::Vec3(0.0f, 0.0f, -1.0f), -nearPlane, clippedPositions, clippedNormals, clippedTexcoords);
    clipPolygon(polygon, count, math::Vec3(1.0f, 0.0f, -horizontalClip), 0.0f, clippedPositions, clippedNormals, clippedTexcoords);
    clipPolygon(polygon, count, math::Vec3(-1.0f, 0.0f, -horizontalClip), 0.0f, clippedPositions, clippedNormals, clippedTexcoords);
    clipPolygon(polygon, count, math::Vec3(0.0f, 1.0f, -inverseFocalLength), 0.0f, clippedPositions, clippedNormals, clippedTexcoords);
    clipPolygon(polygon, count, math::Vec3(0.0f, -1.0f, -inverseFocalLength), 0.0f, clippedPositions, clippedNormals, clippedTexcoords);

    if (count < 3) return;

    std::array<math::Vec3, 8> screen;
    for (size_t i = 0; i < count; ++i) {
        screen[i] = camera.projectView(*polygon[i].position, width, height);
        screen[i].x += aspectLeft;
        screen[i].y += aspectTop;
    }

    float minX = screen[0].x, maxX = minX;
    float minY = screen[0].y, maxY = minY;
    for (size_t i = 1; i < count; ++i) {
        minX = std::min(minX, screen[i].x); maxX = std::max(maxX, screen[i].x);
        minY = std::min(minY, screen[i].y); maxY = std::max(maxY, screen[i].y);
    }

    display::Bounds bounds{
        static_cast<uint32_t>(std::clamp(std::floor(minX), static_cast<float>(clipLeft), static_cast<float>(clipRight))),
        static_cast<uint32_t>(std::clamp(std::floor(minY), static_cast<float>(clipTop), static_cast<float>(clipBottom))),
        static_cast<uint32_t>(std::clamp(std::ceil(maxX), static_cast<float>(clipLeft), static_cast<float>(clipRight))),
        static_cast<uint32_t>(std::clamp(std::ceil(maxY), static_cast<float>(clipTop), static_cast<float>(clipBottom)))
    };
    
    if (bounds.left >= bounds.right || bounds.top >= bounds.bottom) {
        return;
    }

    for (uint32_t t = 1; t + 1 < count; t++) {
        uint32_t a = 0, b = t, c = t + 1;
        float denominator = (screen[b].y - screen[c].y) * (screen[a].x - screen[c].x) + (screen[c].x - screen[b].x) * (screen[a].y - screen[c].y);
        if (denominator == 0.0f) continue;

        const float uStepX = (screen[b].y - screen[c].y) / denominator;
        const float uStepY = (screen[c].x - screen[b].x) / denominator;
        const float vStepX = (screen[c].y - screen[a].y) / denominator;
        const float vStepY = (screen[a].x - screen[c].x) / denominator;
        const float uRowStart = ((screen[b].y - screen[c].y) * (bounds.left - screen[c].x) + (screen[c].x - screen[b].x) * (bounds.top - screen[c].y)) / denominator;
        const float vRowStart = ((screen[c].y - screen[a].y) * (bounds.left - screen[c].x) + (screen[a].x - screen[c].x) * (bounds.top - screen[c].y)) / denominator;

        float uStart = uRowStart;
        float vStart = vRowStart;
        for (uint32_t i = bounds.top; i < bounds.bottom; i++) {
            float u = uStart;
            float v = vStart;
            for (uint32_t j = bounds.left; j < bounds.right; j++, u += uStepX, v += vStepX) {
                float w = 1.0f - u - v;

                if (u >= 0.0f && v >= 0.0f && w >= 0.0f) {
                    const math::Vec3& positionA = *polygon[a].position;
                    const math::Vec3& positionB = *polygon[b].position;
                    const math::Vec3& positionC = *polygon[c].position;
                    const float reciprocalDepth =
                        u / -positionA.z +
                        v / -positionB.z +
                        w / -positionC.z;
                    const float depth = 1.0f / reciprocalDepth;
                    uint32_t index = i * viewport.resolution().width + j;

                    if (depth < viewport.zbuffer()->at(index)) {
                        
                        const math::Vec3 texcoord = (
                            *polygon[a].uv * (u / -positionA.z) +
                            *polygon[b].uv * (v / -positionB.z) +
                            *polygon[c].uv * (w / -positionC.z)
                        ) / reciprocalDepth;
                        graphics::Colour colour = mat->sampleTexture(texcoord.x, texcoord.y);
                        if(colour.a == 0) continue; // skip transparent pixels
                        
                        viewport.zbuffer()->at(index) = depth;
                        
                        const math::Vec3 pixelPosition = (
                            positionA * (u / -positionA.z) +
                            positionB * (v / -positionB.z) +
                            positionC * (w / -positionC.z)
                        ) / reciprocalDepth;

                        
                        const math::Vec3 pixelNormal = (
                            *polygon[a].normal * (u / -positionA.z) +
                            *polygon[b].normal * (v / -positionB.z) +
                            *polygon[c].normal * (w / -positionC.z)
                        ).normalize();

                        const math::Vec3 toCamera = (pixelPosition * -1.0f).normalize();

                        float lighting = std::max(0.0f,(pixelNormal.dot(toCamera) * 0.5f) + 0.5f);
                        if (shadowCamera != nullptr && shadowDepth != nullptr) {
                            float shadow = 0;
                            const math::Vec3 worldPosition = camera.getTransform().applyRotation(pixelPosition) + camera.getPosition();

                            const math::Vec3 worldNormal = camera.getTransform().applyRotation(pixelNormal).normalize();

                            const math::Vec3 toLight = (shadowCamera->getPosition() - worldPosition).normalize();

                            if (worldNormal.dot(toLight) <= 0.0f) {
                                shadow = 1.0f;
                            } else {
                                shadow = shadowAmount(
                                    pixelPosition, pixelNormal, camera, *shadowCamera, *shadowDepth
                                );
                            }
                            
                            lighting *= 1.0f - (1.0f - 0.67f) * shadow;
                        }

                        colour = graphics::Colour(
                            static_cast<uint8_t>(colour.r * lighting),
                            static_cast<uint8_t>(colour.g * lighting),
                            static_cast<uint8_t>(colour.b * lighting),
                            colour.a);

                        Renderer::putPixel(viewport, j, i, colour);
                    }
                }
            }
            uStart += uStepY;
            vStart += vStepY;
        }
    }
}


void Renderer::rasterize(std::vector<display::Viewport>& viewports, const Camera& camera, const geometry::World& world)
{
    const float nearPlane = camera.getNearPlane();
    const math::Transform& cameraTransform = camera.getTransform();
    const Camera* shadowCamera =
        worldShadow != nullptr && worldShadow->ready ? &worldShadow->source : nullptr;
    const graphics::Image<float>* shadowDepth =
        worldShadow != nullptr && worldShadow->ready ? &worldShadow->cache : nullptr;

    for (const geometry::Model& model : world.getVisibleModels())
    {
        const geometry::Mesh& mesh = *model.mesh;
        const math::Transform& modelTransform = model.transform;
        const uint32_t vertexCount = mesh.getNumVertices();
        // const uint32_t faceCount = mesh.getNumFaces();

        std::vector<math::Vec3> positions(vertexCount), normals(vertexCount), texcoords(vertexCount);
        uint8_t numThreads = pool->getNumThreads();
        if (numThreads == 0 || vertexCount < 256) {
            transformBatchVertex(positions, normals, texcoords, {0, vertexCount}, mesh, cameraTransform, modelTransform);
        } else {
            const uint32_t workerCount = std::min<uint32_t>(numThreads, vertexCount);
            const uint32_t chunkSize = (vertexCount + workerCount - 1) / workerCount;

            for (uint32_t thread = 0; thread < workerCount; ++thread) {
                const uint32_t start = thread * chunkSize;
                const uint32_t end = std::min(start + chunkSize, vertexCount);

                pool->add([&, start, end]() {
                    transformBatchVertex(
                        positions, normals, texcoords,
                        {start, end},
                        mesh, cameraTransform, modelTransform);
                });
            }
        }

        pool->wait();
        auto drawViewport = [&](display::Viewport& viewport) {
        for (uint32_t i = 0; i < mesh.getNumFaces(); ++i) {
            const uint32_t i0 = mesh.getIndice(i * 3 + 0);
            const uint32_t i1 = mesh.getIndice(i * 3 + 1);
            const uint32_t i2 = mesh.getIndice(i * 3 + 2);

            const math::Vec3& a = positions[i0];
            const math::Vec3& b = positions[i1];
            const math::Vec3& c = positions[i2];

            const float depthA = -a.z;
            const float depthB = -b.z;
            const float depthC = -c.z;
            const bool allInFront =
                depthA >= nearPlane && depthB >= nearPlane && depthC >= nearPlane;

            if (!allInFront && depthA < nearPlane && depthB < nearPlane && depthC < nearPlane)
                continue;
            
            math::Vec3 normal = (b - a).cross(c - a);
            math::Vec3 toCamera = (a + b + c) / -3.0f;
            
            switch(cullingStyle) {
                case none:
                default:
                    break;
                case backface:
                    if (normal.dot(toCamera) <= 0.0f) {
                        continue;
                    }
                    break;
                case frontface:
                    if (normal.dot(toCamera) >= 0.0f) {
                        continue;
                    }
                    break;
            }
            

            graphics::Material* mat = mesh.getMaterial(i);
            geometry::Triangle tri = {
                {&a, &normals[i0], &texcoords[i0]},
                {&b, &normals[i1], &texcoords[i1]},
                {&c, &normals[i2], &texcoords[i2]},
                mat
            };
            
            drawTriangle(viewport, tri, camera, shadowCamera, shadowDepth);
        }};


        for (display::Viewport& viewport : viewports)
        {
            display::Viewport* ptr_viewport = &viewport;
            pool->add([&, ptr_viewport]() { drawViewport(*ptr_viewport); });
        }
        
        pool->wait();
    }

}


};