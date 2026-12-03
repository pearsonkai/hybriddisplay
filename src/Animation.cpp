#include "Animation.hpp"
#include <cmath>
#include <fstream>

namespace hybriddisplay::graphics {

Animation::Animation() {

}

Animation::Animation(fs::path animFile) {
    elapsedDuration = 0;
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
            vat = Image<Colour>::load(path);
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
    activeKeyframe = updateActiveKeyframe();
}

void Animation::resizeKeyframes(std::size_t index, Keyframe initialization) {
    if(index >= keyframes.size()) {
        keyframes.resize(index + 1, initialization);
    }
}

uint32_t Animation::updateActiveKeyframe() {
    if (keyframes.empty() || totalDuration <= 0.0f) {
        return 0;
    }

    float remaining = std::fmod(elapsedDuration, totalDuration);
    if (remaining < 0.0f) {
        remaining += totalDuration;
    }

    for (std::size_t i = 0; i < keyframes.size(); ++i) {
        if (remaining < keyframes[i].time) {
            return static_cast<uint32_t>(i);
        }
        remaining -= keyframes[i].time;
    }

    return static_cast<uint32_t>(keyframes.size() - 1);
}



void Animation::setElapsed(float set) {
    elapsedDuration = set;
    activeKeyframe = updateActiveKeyframe();
}

void Animation::addElapsed(float delta) {
    if (totalDuration <= 0.0f) {
        elapsedDuration = 0.0f;
        activeKeyframe = 0;
        return;
    }

    elapsedDuration = std::fmod(elapsedDuration + delta, totalDuration);
    if (elapsedDuration < 0.0f) {
        elapsedDuration += totalDuration;
    }
    activeKeyframe = updateActiveKeyframe();
}

float Animation::getElapsed() const {return elapsedDuration; }
float Animation::getDuration() const {return totalDuration; }
uint32_t Animation::getNumFrames() const {return keyframes.size(); }
const Keyframe& Animation::getKeyframe(uint32_t index) const {return keyframes[index % getNumFrames()]; }

math::Vec3 Animation::vertexDisplacement(uint32_t index) const {
    
}

};