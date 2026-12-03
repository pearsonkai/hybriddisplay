#ifndef WORLD_HPP
#define WORLD_HPP

#include <vector>
#include <optional>
#include "Transform.hpp"
#include "Mesh.hpp"
#include "Animation.hpp"


namespace hybriddisplay::geometry {

struct Model {
    std::shared_ptr<Mesh> mesh;
    math::Transform transform;
    std::optional<graphics::Animation> animation;

    Model(std::shared_ptr<Mesh> mesh = nullptr, math::Transform transform = math::Transform());
};

class World {
private:
    std::vector<Model> visible;
public:
    
    World();

    int getNumModels();
    Model& getModel(int index);

    
    const std::vector<Model>& getVisibleModels() const;
    Model& addModel(std::shared_ptr<Mesh> mesh, const math::Transform& transform); // adds a Model to the visible vector
    void updateAnimations(float deltaSeconds);
};

};

#endif