#include "Animation.hpp"
#include <cmath>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <utility>
#include <vector>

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
    std::vector<std::pair<std::size_t, Keyframe::Tween>> frameInterpolations;
    std::vector<std::pair<std::size_t, float>> frameDurations;

    std::string line;
    std::ifstream animStream(animFile);
    if (!animStream.is_open()) {
        throw std::runtime_error("Failed to open animation file: " + animFile.string());
    }

    while (std::getline(animStream, line)) {
        std::istringstream iss(line);
        std::string prefix;
        iss >> prefix;

        if (prefix == "usetex") {
            std::string path = "";
            iss >> path;
            vat = Image<Colour>::load(animFile.parent_path() / fs::path(path));
            if (vat->size.height % 3 != 0) {
                throw std::runtime_error("Animation VAT height must contain three rows per frame: " + path);
            }
            const std::size_t frameCount = vat->size.height / 3;
            if (frameCount == 0) {
                throw std::runtime_error("Animation VAT has no frames: " + path);
            }

        } else if (prefix == "ki") {
            uint32_t index = 0;
            std::string type = "";
            iss >> index >> type;

            Keyframe::Tween interpolation = defaultInterpolation;
            if (type == "constant") {
                interpolation = Keyframe::Tween::constant;
            } else if(type == "lin") {
                interpolation = Keyframe::Tween::linear;
            } else if (type == "quad") {
                interpolation = Keyframe::Tween::quadratic;
            } else {
                throw std::runtime_error("Unknown animation interpolation: " + type);
            }

            if(index == 0) {
                defaultInterpolation = interpolation;
                continue;
            }

            frameInterpolations.emplace_back(index - 1, interpolation);

        } else if (prefix == "kd") {
            uint32_t index = 0;
            float duration = 0;
            iss >> index >> duration;

            if(index == 0) {
                defaultDuration = duration;
                continue;
            }

            frameDurations.emplace_back(index - 1, duration);
        }
    }

    if (!vat) {
        throw std::runtime_error("Animation file has no VAT image: " + animFile.string());
    }

    const std::size_t frameCount = vat->size.height / 3;
    keyframes.assign(frameCount, Keyframe{defaultDuration, defaultInterpolation});
    for (const auto& frameInterpolation : frameInterpolations) {
        if (frameInterpolation.first >= frameCount) {
            throw std::runtime_error("Animation defines more keyframes than its VAT contains: " + animFile.string());
        }
        keyframes[frameInterpolation.first].interpolation = frameInterpolation.second;
    }
    for (const auto& frameDuration : frameDurations) {
        if (frameDuration.first >= frameCount) {
            throw std::runtime_error("Animation defines more keyframes than its VAT contains: " + animFile.string());
        }
        keyframes[frameDuration.first].time = frameDuration.second;
    }

    for (const Keyframe& keyframe : keyframes) {
        totalDuration += keyframe.time;
    }
    updateActiveKeyframe();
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
    const std::size_t row = static_cast<std::size_t>(index) * 3;
    if (!vat || vertex >= vat->size.width || row + 2 >= vat->size.height) {
        throw std::out_of_range("Animation VAT sample is outside the image bounds");
    }

    math::Vec3 coordinate; 
    coordinate.x = vat->get(vertex, static_cast<uint32_t>(row));
    coordinate.y = vat->get(vertex, static_cast<uint32_t>(row + 1));
    coordinate.z = vat->get(vertex, static_cast<uint32_t>(row + 2));

    return coordinate;
}

math::Vec3 Animation::vertexDisplacement(uint32_t vertex) const {
    if (keyframes.empty()) {
        throw std::logic_error("Animation has no keyframes");
    }

    math::Vec3 current = sampleVertex(activeKeyframeIndex, vertex);
    const uint32_t nextFrameIndex = (activeKeyframeIndex + 1) % getNumFrames();
    math::Vec3 next = sampleVertex(nextFrameIndex, vertex);
    math::Vec3 between = {0,0,0};
    Keyframe::Tween interpolation = currentKeyframe.interpolation;

    switch (interpolation) {
        default:
        case Keyframe::Tween::blank:
            break;
        case Keyframe::Tween::linear:
            float percent = elapsedKeyframeDuration / currentKeyframe.time;
            between = (current * (1 - percent)) + (next * percent);
            break;
    }

    return between;
}

};