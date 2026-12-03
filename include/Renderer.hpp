#ifndef RENDERER_HPP
#define RENDERER_HPP

#include "Screen.hpp"
#include "Pool.hpp"
#include "Camera.hpp"
#include "World.hpp"

namespace hybriddisplay::rendering {

enum Culling {
    none = 0,
    backface = 1,
    frontface = 2
};

class Renderer {

private:
    threading::Pool* pool = nullptr;
    Culling cullingStyle = backface;
    struct RenderScene {
        struct ModelVertices {
            std::vector<math::Vec3> positions, normals, texcoords;
        };
        std::vector<ModelVertices> models;
        std::vector<geometry::Triangle> triangles;
    };
    struct Shadow {
        Camera source;
        graphics::Image<float> cache;
        bool ready = false;
    };
    Shadow * worldShadow = nullptr;

    RenderScene transformScene(const Camera& camera, const geometry::World& world) const;
    void rasterizeScene(std::vector<display::Viewport>& viewports, const Camera& camera, const RenderScene& scene);
    void raytraceScene(std::vector<display::Viewport>& viewports, const Camera& camera, const RenderScene& scene);
    void wireframeScene(std::vector<display::Viewport>& viewports, const Camera& camera, const RenderScene& scene);
    void renderViewport(display::Viewport& viewport, const Camera& camera, const std::vector<geometry::Triangle>& triangles);
    static void transformBatchVertex(std::vector<math::Vec3>& positions, std::vector<math::Vec3>& normals, std::vector<math::Vec3>& texcoords, const std::array<uint32_t, 2>& range, const geometry::Mesh& mesh, const math::Transform& cameraTransform, const math::Transform& transform);

public:
    
    Renderer();
    Renderer(threading::Pool* _pool);

    static const math::Vec3 project(const Camera& camera, const geometry::Vertex& vertex, const math::Transform& modelTransform, const display::Viewport& viewport);

    static void putPixel(display::Viewport& viewport, int32_t localX, int32_t localY, const graphics::Colour& colour);
    static void putPixel(display::Viewport& viewport, uint32_t index, const graphics::Colour& colour);

    static bool clipLineToBounds(const display::Viewport& viewport, math::Vec3& p0, math::Vec3& p1);
    static void drawLine(display::Viewport& viewport, const math::Vec3& v0, const math::Vec3& v1, const graphics::Colour& colour = graphics::COLOUR_MAGENTA);
    static void drawTriangle(
        display::Viewport& viewport,
        const geometry::Triangle& tri,
        const Camera& camera,
        const Camera* shadowCamera = nullptr,
        const graphics::Image<float>* shadowDepth = nullptr
    );
    static void outlineViewport(display::Viewport& viewport, graphics::Colour colour = graphics::COLOUR_RED);
    
    void wireframe(std::vector<display::Viewport>& viewports, const Camera& camera, const geometry::World& world);
    void rasterize(std::vector<display::Viewport>& viewports, const Camera& camera, const geometry::World& world);
    void raytrace(std::vector<display::Viewport>& viewports, const Camera& camera, const geometry::World& world);
    void skybox(std::vector<display::Viewport>& viewports, const Camera& camera, const graphics::Image<graphics::Colour>& image);
    void shadow(display::Screen& screen, const Camera& camera, const geometry::World& world);
};

};

#endif