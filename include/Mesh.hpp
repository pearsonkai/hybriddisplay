#ifndef MESH_HPP
#define MESH_HPP

#include "Animation.hpp"
#include <array>
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

namespace hybriddisplay::geometry {
    
struct Vertex {
    const math::Vec3* position;
    const math::Vec3* normal;
    const math::Vec3* uv;
    //math::Vec3 tangent, bitangent; // tangent and bitangent vectors for normal mapping
};

struct Triangle {
    Vertex v0, v1, v2;
    const graphics::Material* material;
    math::Vec3 getNormal() const;
};

class Mesh {
private:
    std::vector<Triangle> triangles;
    std::vector<math::Vec3> positions;
    std::vector<math::Vec3> normals;
    std::vector<math::Vec3> texcoords;

    std::vector<uint32_t> materialIndices;
    std::vector<graphics::Material*> materials;
    std::vector<std::shared_ptr<graphics::Material>> ownedMaterials;

    std::vector<graphics::Animation> animations;

    void loadMaterials(const std::vector<fs::path>& materialLibraries, std::unordered_map<std::string, uint32_t>& materialLookup);
    void interpolateNormals(std::vector<std::array<uint32_t, 3>>& vertices);
    Mesh(fs::path obj, bool interpolateNormals = false);
public:
    Mesh() = default;
    Mesh(const Mesh& other);
    Mesh& operator=(const Mesh& other);
    Mesh(Mesh&&) noexcept = default;
    Mesh& operator=(Mesh&&) noexcept = default;
    static std::shared_ptr<Mesh> load(fs::path obj, bool interpolateNormals = false);
    static std::shared_ptr<Mesh> check(fs::path obj);
    
    uint32_t getNumFaces() const;
    uint32_t getNumVertices() const;
    uint32_t getNumPositions() const;
    uint32_t getPositionIndex(uint32_t cornerIndex) const;

    uint32_t getIndice(uint32_t) const;
    Triangle getTri(uint32_t index) const;
    std::vector<uint32_t> getTriIndices(uint32_t index) const;
    std::vector<Triangle> getAllTri() const;

    const Vertex& getVertex(uint32_t index) const;
    std::vector<Vertex> getAllVertices() const;

    graphics::Material* getMaterial(uint32_t index) const;
};

};

#endif