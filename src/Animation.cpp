#include "Animation.hpp"
#include <cmath>
#include <fstream>

namespace hybriddisplay::graphics {

Animation::Animation() {

}

Animation::Animation(fs::path animFile) {
    elapsedTotalDuration = 0.0f;
    elapsedKeyframeDuration = 0.0f;
    totalDuration = 0;
    keyframes = std::vector<Keyframe>();
    vat = nullptr;
    Keyframe::Tween defaultInterpolation = Keyframe::Tween::constant;
    float defaultDuration = 0.5f;

    std::string line;
    std::ifstream animStream(animFile);
    while (std::getline(animStream, line)) {
        std::istringstream iss(line);
        std::string prefix;
        iss >> prefix;

        if (prefix == "usetex") {
            std::string path = "";
            iss >> path;
            vat = Image<Colour>::load(animFile.parent_path() / fs::path(path));
            resizeKeyframes(vat->size.height, Keyframe{defaultDuration, defaultInterpolation});

        } else if (prefix == "ki") {
            uint32_t index = 0;
            std::string type = "";
            iss >> index >> type;

            Keyframe::Tween interpolation;
            if (type == "constant") {
                interpolation = Keyframe::Tween::constant;
            } else if(type == "lin") {
                interpolation = Keyframe::Tween::linear;
            } else if (type == "quad") {
                interpolation = Keyframe::Tween::quadratic;
            }

            if(index == 0) {
                defaultInterpolation = interpolation;
                continue;
            }

            resizeKeyframes(index, Keyframe{defaultDuration, defaultInterpolation});
            
            keyframes[index].interpolation = interpolation;

        } else if (prefix == "kd") {
            uint32_t index = 0;
            float duration = 0;
            iss >> index >> duration;

            if(index == 0) {
                defaultDuration = duration;
                continue;
            }

            resizeKeyframes(index, Keyframe{defaultDuration, defaultInterpolation});

            keyframes[index].time = duration;
        }
    }

    for(int i = 0; i < keyframes.size(); i++) {
        totalDuration += keyframes[i].time;
    }
    updateActiveKeyframe();
}

void Animation::resizeKeyframes(std::size_t index, Keyframe initialization) {
    if(index >= keyframes.size()) {
        keyframes.resize(index + 1, initialization);
    }
}

void Animation::updateActiveKeyframe() {
    if (keyframes.empty() || totalDuration <= 0.0f) {
        elapsedTotalDuration = 0.0f;
        elapsedKeyframeDuration = 0.0f;
        activeKeyframeIndex = 0;
        currentKeyframe = Keyframe{0.0f, Keyframe::Tween::blank};
        nextKeyframe = currentKeyframe;
        return;
    }

    elapsedTotalDuration = std::fmod(elapsedTotalDuration, totalDuration);
    if (elapsedTotalDuration < 0.0f) {
        elapsedTotalDuration += totalDuration;
    }

    float remaining = elapsedTotalDuration;
    std::size_t selectedIndex = keyframes.size() - 1;
    elapsedKeyframeDuration = keyframes.back().time;
    for (std::size_t i = 0; i < keyframes.size(); ++i) {
        const float duration = keyframes[i].time;
        if (remaining < duration) {
            selectedIndex = i;
            elapsedKeyframeDuration = remaining;
            break;
        }
        remaining -= duration;
    }

    activeKeyframeIndex = static_cast<uint32_t>(selectedIndex);
    currentKeyframe = keyframes[selectedIndex];
    nextKeyframe = keyframes[(selectedIndex + 1) % keyframes.size()];
}



void Animation::setElapsed(float set) {
    elapsedTotalDuration = set;
    updateActiveKeyframe();
}

void Animation::addElapsed(float delta) {
    elapsedTotalDuration += delta;
    updateActiveKeyframe();
}

float Animation::getElapsed() const {return elapsedTotalDuration; }
float Animation::getDuration() const {return totalDuration; }
uint32_t Animation::getNumFrames() const {return keyframes.size(); }
const Keyframe& Animation::sampleKeyframe(uint32_t index) const {return keyframes[index % getNumFrames()]; }



math::Vec3 Animation::sampleVertex(uint32_t index, uint32_t vertex) const {
    math::Vec3 coordinate; 
    coordinate.x = vat->get(vertex, index + 0);
    coordinate.y = vat->get(vertex, index + 1);
    coordinate.z = vat->get(vertex, index + 2);

    return coordinate;
}

math::Vec3 Animation::vertexDisplacement(uint32_t vertex) const {
    math::Vec3 current = sampleVertex(activeKeyframeIndex, vertex);
    math::Vec3 next = sampleVertex(activeKeyframeIndex + 1, vertex);
    math::Vec3 between = {0,0,0};
    Keyframe::Tween interpolation = currentKeyframe.interpolation;

    switch (interpolation) {
        default:
        case Keyframe::Tween::blank:
            break;
        case Keyframe::Tween::linear:
            float percent = elapsedKeyframeDuration / currentKeyframe.time;
            between = (current * percent) + (next * (1 - percent));
            break;
    }

    return between;
}

};