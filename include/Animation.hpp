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
    
    float elapsedTotalDuration = 0.0f;
    float elapsedKeyframeDuration = 0.0f;
    float totalDuration = 0.0f;

    uint32_t activeKeyframeIndex = 0;
    std::vector<Keyframe> keyframes;
    Keyframe currentKeyframe{0.0f, Keyframe::Tween::blank};
    Keyframe nextKeyframe{0.0f, Keyframe::Tween::blank};

    void resizeKeyframes(std::size_t index, Keyframe initialization);
    void updateActiveKeyframe();
    
    const Keyframe& sampleKeyframe(uint32_t index) const;
    math::Vec3 sampleVertex(uint32_t index, uint32_t vertex) const;
public:
    Animation();
    Animation(fs::path animFile);

    void setElapsed(float set);
    void addElapsed(float delta);

    float getElapsed() const;
    float getDuration() const;
    uint32_t getNumFrames() const;

    math::Vec3 vertexDisplacement(uint32_t index) const;
};

};

#endif