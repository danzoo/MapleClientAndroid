#pragma once

#include <cstdint>

namespace ms {
// The game picture's post-processing filter, stored as its index in the Settings SceneFilter entry.
// DLS is the sharpening filter from gu-native (Winlator-Ludashi's applyDLS at full strength:
// stronger contrast and colour, then an unsharp mask of the four nearest texels).
enum class SceneFilterId : uint8_t {
    OFF = 0,
    DLS = 1,
};

constexpr uint8_t SCENE_FILTER_COUNT = 2;
}  // namespace ms
