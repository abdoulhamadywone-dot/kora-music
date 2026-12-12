#pragma once
#include <vector>
#include <utility>

struct FactoryPreset {
    const char* category;
    const char* name;
    std::vector<std::pair<const char*, float>> values; // parameter id -> real (denormalised) value
};

const std::vector<FactoryPreset>& factoryPresets();
