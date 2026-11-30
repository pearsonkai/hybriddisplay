#include "Mesh.hpp"
#include <algorithm>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <unordered_map>
#include <cstdlib>
#include <cmath>
#include <functional>
#include <limits>
#include <utility>

namespace hybriddisplay::geometry {

math::Vec3 Triangle::getNormal() const {
    const math::Vec3 p0 = *v0.position;
    const math::Vec3 p1 = *v1.position;
    const math::Vec3 p2 = *v2.position;
    
    math::Vec3 normal = (p0 - p1).cross(p0 - p2).normalize();
    return normal;
}

Mesh::Mesh(const Mesh& other)
    : positions(other.positions),
      normals(other.normals),
      texcoords(other.texcoords),
      materialIndices(other.materialIndices),
      materials(other.materials),
      ownedMaterials(other.ownedMaterials) {
    const auto copyVertex = [&](const Vertex& vertex) {
        const size_t positionIndex = static_cast<size_t>(vertex.position - other.positions.data());
        const size_t normalIndex = static_cast<size_t>(vertex.normal - other.normals.data());
        const size_t texcoordIndex = static_cast<size_t>(vertex.uv - other.texcoords.data());
        return Vertex{
            &positions[positionIndex],
            &normals[normalIndex],
            &texcoords[texcoordIndex]
        };
    };

    triangles.reserve(other.triangles.size());
    for (const Triangle& triangle : other.triangles) {
        triangles.push_back({
            copyVertex(triangle.v0),
            copyVertex(triangle.v1),
            copyVertex(triangle.v2),
            triangle.material
        });
    }
}

Mesh& Mesh::operator=(const Mesh& other) {
    if (this != &other) {
        Mesh copy(other);
        *this = std::move(copy);
    }
    return *this;
}

Mesh::Mesh(fs::path obj, bool interpolateNormals) {
    std::ifstream objFile(obj);
    if (!objFile.is_open()) {
        throw std::runtime_error("Failed to open OBJ file: " + obj.string());
    }

    std::vector<fs::path> materialLibraries;
    std::vector<std::string> faceMaterialNames;
    std::string currentMaterialName;
    constexpr uint32_t missingIndex = std::numeric_limits<uint32_t>::max();
    std::vector<std::array<uint32_t, 3>> vertexIndices;

    auto resolveIndex = [](int index, size_t count) -> uint32_t {
        const int resolved = index > 0 ? index - 1 : static_cast<int>(count) + index;
        if (index == 0 || resolved < 0 || static_cast<size_t>(resolved) >= count)
            throw std::runtime_error("OBJ index is outside the available data");
        return static_cast<uint32_t>(resolved);
    };

    std::string line;
    while (std::getline(objFile, line)) {
        std::istringstream iss(line);
        std::string prefix;
        iss >> prefix;

        if (prefix == "v") {
            float x, y, z;
            iss >> x >> y >> z;
            positions.emplace_back(x, y, z);
        } else if (prefix == "vn") {
            float x, y, z;
            iss >> x >> y >> z;
            normals.emplace_back(x, y, z);
        } else if (prefix == "vt") {
            float u, v;
            iss >> u >> v;
            texcoords.emplace_back(u, v, 0.0f);
        } else if (prefix == "mtllib") {
            std::string libraryName;
            while (iss >> libraryName) {
                materialLibraries.push_back(obj.parent_path() / libraryName);
            }
        } else if (prefix == "usemtl") {
            iss >> currentMaterialName;
        } else if (prefix == "f") {
            std::vector<std::array<uint32_t, 3>> face;
            std::string faceToken;
            while (iss >> faceToken) {
                std::array<uint32_t, 3> indices{missingIndex, missingIndex, missingIndex};
                std::stringstream tokenStream(faceToken);
                std::string indexPart;
                if (!std::getline(tokenStream, indexPart, '/') || indexPart.empty()) {
                    throw std::runtime_error("Invalid OBJ face reference: " + faceToken);
                }
                indices[0] = resolveIndex(std::stoi(indexPart), positions.size());
                if (std::getline(tokenStream, indexPart, '/') && !indexPart.empty()) {
                    indices[2] = resolveIndex(std::stoi(indexPart), texcoords.size());
                }
                if (std::getline(tokenStream, indexPart, '/') && !indexPart.empty()) {
                    indices[1] = resolveIndex(std::stoi(indexPart), normals.size());
                }
                if (std::getline(tokenStream, indexPart, '/')) {
                    throw std::runtime_error("Invalid OBJ face reference: " + faceToken);
                }

                face.push_back(indices);
            }

            if (face.size() < 3) {
                throw std::runtime_error("OBJ face has fewer than three vertices");
            }

            for (size_t faceIndex = 1; faceIndex + 1 < face.size(); ++faceIndex) {
                vertexIndices.insert(vertexIndices.end(), {
                    face[0], face[faceIndex], face[faceIndex + 1]
                });
                faceMaterialNames.push_back(currentMaterialName);
            }
        }
    }

    const uint32_t defaultTexcoord = static_cast<uint32_t>(texcoords.size());
    texcoords.emplace_back(0.0f, 0.0f, 0.0f);
    for (size_t index = 0; index < vertexIndices.size(); index += 3) {
        const bool hasNormals = vertexIndices[index][1] != missingIndex &&
            vertexIndices[index + 1][1] != missingIndex &&
            vertexIndices[index + 2][1] != missingIndex;
        uint32_t generatedNormal = missingIndex;
        if (!hasNormals) {
            const math::Vec3& a = positions[vertexIndices[index][0]];
            const math::Vec3& b = positions[vertexIndices[index + 1][0]];
            const math::Vec3& c = positions[vertexIndices[index + 2][0]];
            generatedNormal = static_cast<uint32_t>(normals.size());
            normals.push_back((b - a).cross(c - a).normalize());
        }

        for (size_t corner = index; corner < index + 3; ++corner) {
            if (!hasNormals)
                vertexIndices[corner][1] = generatedNormal;
            if (vertexIndices[corner][2] == missingIndex)
                vertexIndices[corner][2] = defaultTexcoord;
        }
    }

    std::unordered_map<std::string, uint32_t> materialLookup;
    loadMaterials(materialLibraries, materialLookup);
    materialIndices.reserve(faceMaterialNames.size());
    for (const std::string& materialName : faceMaterialNames) {
        const auto material = materialLookup.find(materialName);
        materialIndices.push_back(material == materialLookup.end() ? 0 : material->second);
    }

    if (interpolateNormals)
        this->interpolateNormals(vertexIndices);

    const auto makeVertex = [&](uint32_t index) {
        const std::array<uint32_t, 3>& indices = vertexIndices[index];
        return Vertex{
            &positions[indices[0]],
            &normals[indices[1]],
            &texcoords[indices[2]]
        };
    };
    triangles.reserve(faceMaterialNames.size());
    for (uint32_t faceIndex = 0; faceIndex < faceMaterialNames.size(); ++faceIndex) {
        const graphics::Material* material = materials[materialIndices[faceIndex]];
        const uint32_t vertexIndex = faceIndex * 3;
        triangles.push_back({
            makeVertex(vertexIndex),
            makeVertex(vertexIndex + 1),
            makeVertex(vertexIndex + 2),
            material
        });
    }
}



void Mesh::loadMaterials(const std::vector<fs::path>& materialLibraries, std::unordered_map<std::string, uint32_t>& materialLookup) {
    auto fallback = std::make_shared<graphics::Material>();
    materials.push_back(fallback.get());
    ownedMaterials.push_back(std::move(fallback));
    materialLookup.emplace("", 0);

    for (const fs::path& libraryPath : materialLibraries) {
        std::ifstream materialFile(libraryPath);
        if (!materialFile.is_open()) {
            throw std::runtime_error("Failed to open material library: " + libraryPath.string());
        }

        std::shared_ptr<graphics::Material> currentMaterial;
        std::string line;
        while (std::getline(materialFile, line)) {
            std::istringstream iss(line);
            std::string directive;
            iss >> directive;

            if (directive == "newmtl") {
                std::string name;
                std::getline(iss >> std::ws, name);
                currentMaterial = std::make_shared<graphics::Material>();
                materialLookup[name] = static_cast<uint32_t>(materials.size());
                materials.push_back(currentMaterial.get());
                ownedMaterials.push_back(currentMaterial);
            } else if (currentMaterial &&
                       (directive == "Ka" || directive == "Kd" || directive == "Ks")) {
                float red, green, blue;
                if (!(iss >> red >> green >> blue)) {
                    throw std::runtime_error("Invalid " + directive + " colour in material library: " + libraryPath.string());
                }

                const auto channel = [](float value) {
                    return static_cast<uint8_t>(std::lround(std::clamp(value, 0.0f, 1.0f) * 255.0f));
                };
                const graphics::Colour colour(channel(red), channel(green), channel(blue));
                if (directive == "Ka")
                    currentMaterial->setAmbient(colour);
                else if (directive == "Kd")
                    currentMaterial->setDiffuse(colour);
                else
                    currentMaterial->setSpecular(colour);
            } else if (directive == "map_Kd" && currentMaterial) {
                std::string textureName;
                std::getline(iss >> std::ws, textureName);
                const fs::path texturePath = libraryPath.parent_path() / textureName;
                if (!textureName.empty() && fs::exists(texturePath))
                    currentMaterial->loadTextureMap(graphics::Image<graphics::Colour>::load(texturePath));
            } else if (currentMaterial && (directive == "map_bump" || directive == "bump")) {
                std::vector<std::string> tokens;
                std::string token;
                while (iss >> token) tokens.push_back(token);

                size_t pathStart = 0;
                for (size_t i = 0; i < tokens.size() && !tokens[i].empty() && tokens[i][0] == '-';) {
                    const std::string option = tokens[i++];
                    size_t values = 0;
                    if (option == "-bm" || option == "-boost" || option == "-clamp" ||
                        option == "-imfchan" || option == "-type" || option == "-texres" ||
                        option == "-blendu" || option == "-blendv" || option == "-cc" ||
                        option == "-colorspace") values = 1;
                    else if (option == "-mm") values = 2;
                    else if (option == "-o" || option == "-s" || option == "-t") {
                        while (i < tokens.size() && values < 3) {
                            char* end = nullptr;
                            std::strtof(tokens[i].c_str(), &end);
                            if (end == tokens[i].c_str() || *end != '\0') break;
                            ++i;
                            ++values;
                        }
                    } else {
                        throw std::runtime_error("Unsupported bump map option: " + option);
                    }

                    if (values && option != "-o" && option != "-s" && option != "-t") {
                        if (i + values > tokens.size())
                            throw std::runtime_error("Missing value for bump map option: " + option);
                        i += values;
                    }
                    pathStart = i;
                }

                std::string normalName;
                for (size_t i = pathStart; i < tokens.size(); ++i) {
                    if (!normalName.empty()) normalName += ' ';
                    normalName += tokens[i];
                }
                const fs::path texturePath = libraryPath.parent_path() / normalName;
                if (!normalName.empty() && fs::exists(texturePath))
                    currentMaterial->loadNormalMap(graphics::Image<math::Vec3>::load(texturePath));
            }
        }
    }
}

void Mesh::interpolateNormals(std::vector<std::array<uint32_t, 3>>& vertices) {
    struct PositionKey {
        float x;
        float y;
        float z;

        bool operator==(const PositionKey& other) const {
            return x == other.x && y == other.y && z == other.z;
        }
    };
    struct PositionHash {
        size_t operator()(const PositionKey& position) const {
            size_t hash = std::hash<float>{}(position.x);
            hash ^= std::hash<float>{}(position.y) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
            hash ^= std::hash<float>{}(position.z) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
            return hash;
        }
    };
    const auto keyFor = [](const math::Vec3& position) {
        return PositionKey{position.x, position.y, position.z};
    };

    std::unordered_map<PositionKey, math::Vec3, PositionHash> normalSums;
    normalSums.reserve(positions.size());
    for (size_t index = 0; index + 2 < vertices.size(); index += 3) {
        const math::Vec3& a = positions[vertices[index][0]];
        const math::Vec3& b = positions[vertices[index + 1][0]];
        const math::Vec3& c = positions[vertices[index + 2][0]];
        const math::Vec3 faceNormal = (b - a).cross(c - a);
        if (!std::isfinite(faceNormal.x) || !std::isfinite(faceNormal.y) ||
            !std::isfinite(faceNormal.z) || faceNormal.magnitude() == 0.0f) {
            continue;
        }

        normalSums[keyFor(a)] += faceNormal;
        normalSums[keyFor(b)] += faceNormal;
        normalSums[keyFor(c)] += faceNormal;
    }

    std::vector<math::Vec3> interpolatedNormals;
    interpolatedNormals.reserve(positions.size());
    for (const math::Vec3& position : positions) {
        const auto normal = normalSums.find(keyFor(position));
        if (normal != normalSums.end()) {
            interpolatedNormals.push_back(normal->second.normalize());
        } else {
            interpolatedNormals.emplace_back(0.0f, 0.0f, 0.0f);
        }
    }
    normals = std::move(interpolatedNormals);
    for (std::array<uint32_t, 3>& vertex : vertices)
        vertex[1] = vertex[0];
}












uint32_t Mesh::getNumFaces() const {
    return static_cast<uint32_t>(triangles.size());
}

uint32_t Mesh::getNumVertices() const {
    return static_cast<uint32_t>(triangles.size() * 3);
}

const Vertex& Mesh::getVertex(uint32_t index) const {
    const Triangle& triangle = triangles[index / 3];
    switch (index % 3) {
    case 0: return triangle.v0;
    case 1: return triangle.v1;
    default: return triangle.v2;
    }
}

Triangle Mesh::getTri(uint32_t index) const {
    return triangles[index];
}

uint32_t Mesh::getIndice(uint32_t index) const {
    return index;
}

std::vector<uint32_t> Mesh::getTriIndices(uint32_t index) const {
    const uint32_t faceIndex = index * 3;
    return {
        faceIndex,
        faceIndex + 1,
        faceIndex + 2
    };
}

std::vector<Triangle> Mesh::getAllTri() const {
    return triangles;
}

std::vector<Vertex> Mesh::getAllVertices() const {
    std::vector<Vertex> result;
    result.reserve(getNumVertices());
    for (uint32_t index = 0; index < getNumVertices(); ++index)
        result.push_back(getVertex(index));
    return result;
}


graphics::Material* Mesh::getMaterial(uint32_t index) const {
    return materials[materialIndices[index]];
}

}