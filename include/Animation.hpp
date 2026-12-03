#ifndef ANIMATION_H
#define ANIMATION_H

#include "Material.hpp"

namespace hybriddisplay::graphics {

struct Keyframe { 
    enum Tween {
        blank = 0,
        constant = 1,
        linear = 2,
        quadratic = 3,
    };
    float time;
    Tween interpolation;
};

class Animation {
    
private:
    std::shared_ptr<const Image<Colour>> vat;
    
    float elapsedDuration = 0.0f;
    float totalDuration = 0.0f;

    uint32_t activeKeyframe = 0;
    std::vector<Keyframe> keyframes;

    void resizeKeyframes(std::size_t index, Keyframe initialization);
    uint32_t updateActiveKeyframe();
public:
    Animation();
    Animation(fs::path animFile);

    void setElapsed(float set);
    void addElapsed(float delta);

    float getElapsed() const;
    float getDuration() const;
    uint32_t getNumFrames() const;
    const Keyframe& getKeyframe(uint32_t index) const;

    math::Vec3 vertexDisplacement(uint32_t index) const;
};

};

#endif