#include "Renderer.hpp"
#include <algorithm>
#include <cmath>

namespace hybriddisplay::rendering {

Renderer::Renderer() {
    
}

Renderer::Renderer(threading::Pool* _pool) {
    pool = _pool;
}

void Renderer::putPixel(display::Viewport& viewport, int32_t localX, int32_t localY, const graphics::Colour& colour) {
    const uint32_t index = viewport.resolution().width * static_cast<uint32_t>(localY) + static_cast<uint32_t>(localX);
    putPixel(viewport,index,colour);
}

void Renderer::putPixel(display::Viewport& viewport, uint32_t index, const graphics::Colour& colour) {
    if(colour.a == 255) {
        (*viewport.framebuffer())[index] = colour;
        return;
    }
        
    graphics::Colour bottom = graphics::Colour((*viewport.framebuffer())[index]);
    (*viewport.framebuffer())[index] = bottom.layer(colour);
}

void Renderer::drawLine(display::Viewport& viewport, const math::Vec3& p0, const math::Vec3& p1, const graphics::Colour& colour) {
    math::Vec3 clipped0 = p0;
    math::Vec3 clipped1 = p1;
    if (!clipLineToBounds(viewport, clipped0, clipped1))
        return;

    int x0 = static_cast<int>(std::lround(clipped0.x));
    int y0 = static_cast<int>(std::lround(clipped0.y));
    int x1 = static_cast<int>(std::lround(clipped1.x));
    int y1 = static_cast<int>(std::lround(clipped1.y));

    const int dx = std::abs(x1 - x0);
    const int dy = std::abs(y1 - y0);
    const int sx = (x0 < x1) ? 1 : -1;
    const int sy = (y0 < y1) ? 1 : -1;
    int err = dx - dy;

    while (true) {
        putPixel(viewport, x0, y0, colour);

        if (x0 == x1 && y0 == y1)
            break;

        const int e2 = err * 2;
        if (e2 > -dy) {
            err -= dy;
            x0 += sx;
        }
        if (e2 < dx) {
            err += dx;
            y0 += sy;
        }
    }
}

void Renderer::outlineViewport(display::Viewport& viewport, graphics::Colour colour)
{
    const int left = viewport.tileBounds.left;
    const int top = viewport.tileBounds.top;
    const int right = viewport.tileBounds.right - 1;
    const int bottom = viewport.tileBounds.bottom - 1;
    drawLine(viewport, math::Vec3(left, top), math::Vec3(right, top), colour);
    drawLine(viewport, math::Vec3(right, top), math::Vec3(right, bottom), colour);
    drawLine(viewport, math::Vec3(right, bottom), math::Vec3(left, bottom), colour);
    drawLine(viewport, math::Vec3(left, bottom), math::Vec3(left, top), colour);
}





// ADD SIMD OPTION IN FUTURE
void Renderer::transformBatchVertex(std::vector<math::Vec3>& positions, std::vector<math::Vec3>& normals, std::vector<math::Vec3>& texcoords, const std::array<uint32_t, 2>& range, const geometry::Mesh& mesh, const math::Transform& cameraTransform, const math::Transform& modelTransform) {
    for(uint32_t i = range[0]; i < range[1]; i++) {
        const geometry::Vertex& vertex = mesh.getVertex(i);
        positions[i] = cameraTransform.applyInverseRotation(
            modelTransform.applyPosition(*vertex.position) - cameraTransform.getPosition());
        normals[i] = cameraTransform.applyInverseRotation(
            modelTransform.applyRotation(*vertex.normal));
        texcoords[i] = *vertex.uv;
    }
}

Renderer::RenderScene Renderer::transformScene(const Camera& camera, const geometry::World& world) const {
    const std::vector<geometry::Model>& models = world.getVisibleModels();
    RenderScene scene;
    scene.models.reserve(models.size());

    for (const geometry::Model& model : models) {
        if (!model.mesh)
            continue;

        const geometry::Mesh& mesh = *model.mesh;
        scene.models.emplace_back();
        RenderScene::ModelVertices& vertices = scene.models.back();
        const uint32_t vertexCount = mesh.getNumVertices();
        vertices.positions.resize(vertexCount);
        vertices.normals.resize(vertexCount);
        vertices.texcoords.resize(vertexCount);

        const uint8_t numThreads = pool ? pool->getNumThreads() : 0;
        if (numThreads == 0 || vertexCount < 256) {
            transformBatchVertex(
                vertices.positions, vertices.normals, vertices.texcoords,
                {0, vertexCount}, mesh, camera.getTransform(), model.transform);
        } else {
            const uint32_t workerCount = std::min<uint32_t>(numThreads, vertexCount);
            const uint32_t chunkSize = (vertexCount + workerCount - 1) / workerCount;
            for (uint32_t thread = 0; thread < workerCount; ++thread) {
                const uint32_t start = thread * chunkSize;
                const uint32_t end = std::min(start + chunkSize, vertexCount);
                pool->add([&, start, end]() {
                    transformBatchVertex(
                        vertices.positions, vertices.normals, vertices.texcoords,
                        {start, end}, mesh, camera.getTransform(), model.transform);
                });
            }
            pool->wait();
        }

        if (model.animation) {
            const math::Transform& modelTransform = model.transform;
            const math::Transform& cameraTransform = camera.getTransform();

            for (uint32_t cornerIndex = 0; cornerIndex < vertexCount; ++cornerIndex) {
                const geometry::Vertex& vertex = mesh.getVertex(cornerIndex);
                const uint32_t positionIndex = mesh.getPositionIndex(cornerIndex);
                const math::Vec3 localPosition = *vertex.position + model.animation->vertexDisplacement(positionIndex);
                vertices.positions[cornerIndex] = cameraTransform.applyInverseRotation(modelTransform.applyPosition(localPosition) - cameraTransform.getPosition());
            }
        }

        for (uint32_t face = 0; face < mesh.getNumFaces(); ++face) {
            const geometry::Triangle source = mesh.getTri(face);
            const uint32_t i0 = mesh.getIndice(face * 3);
            const uint32_t i1 = mesh.getIndice(face * 3 + 1);
            const uint32_t i2 = mesh.getIndice(face * 3 + 2);
            scene.triangles.push_back({
                {&vertices.positions[i0], &vertices.normals[i0], &vertices.texcoords[i0]},
                {&vertices.positions[i1], &vertices.normals[i1], &vertices.texcoords[i1]},
                {&vertices.positions[i2], &vertices.normals[i2], &vertices.texcoords[i2]},
                source.material
            });
        }
    }

    return scene;
}

void Renderer::rasterize(std::vector<display::Viewport>& viewports, const Camera& camera, const geometry::World& world) {
    const RenderScene scene = transformScene(camera, world);
    rasterizeScene(viewports, camera, scene);
}

void Renderer::raytrace(std::vector<display::Viewport>& viewports, const Camera& camera, const geometry::World& world) {
    if (!(camera.getFocalLength() > 0.0f))
        return;
    const RenderScene scene = transformScene(camera, world);
    raytraceScene(viewports, camera, scene);
}

void Renderer::wireframe(std::vector<display::Viewport>& viewports, const Camera& camera, const geometry::World& world) {
    const RenderScene scene = transformScene(camera, world);
    wireframeScene(viewports, camera, scene);
}


};