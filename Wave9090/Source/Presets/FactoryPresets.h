#pragma once

#include "Engine/SynthParams.h"

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace wave9090::presets
{

inline constexpr std::size_t kFactoryPresetCount = 500;

struct FactoryPreset
{
    std::string name;
    std::string category;
    SynthParams params;
};

const std::vector<FactoryPreset>& getFactoryPresets() noexcept;
std::size_t getFactoryPresetCount() noexcept;
const char* getFactoryPresetCategory (std::size_t index) noexcept;

} // namespace wave9090::presets
