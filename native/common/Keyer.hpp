#pragma once

#include <functional>
#include <vector>

namespace ck {
// Top-down, interleaved, straight scene-linear RGB in; straight scene-linear RGBA out.
// Throws std::runtime_error on worker/transport errors. Throws Cancelled on host abort.
struct Cancelled {};
std::vector<float> key_frame(int width, int height, const std::vector<float>& rgb,
                             float despill, const std::function<bool()>& cancelled = {});
}
