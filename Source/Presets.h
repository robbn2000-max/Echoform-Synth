#pragma once
#include <juce_core/juce_core.h>
#include <vector>
#include <utility>

namespace ef
{
struct FactoryPreset
{
    const char* name;
    std::vector<std::pair<const char*, float>> values; // synth params not listed use defaults
};
const std::vector<FactoryPreset>& factoryPresets();
const std::vector<FactoryPreset>& bassPresets();   // only bass-lab + kick parameters
} // namespace ef
