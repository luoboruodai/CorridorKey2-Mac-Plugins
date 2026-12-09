#pragma once

#include "DDImage/Box.h"
#include "Keyer.hpp"

#include <array>
#include <cstddef>

namespace ck_nuke {
using DD::Image::Box;

// Float strides; an absent channel has offset -1. The base points to the
// pixel at the lower left corner of the region, not necessarily (0, 0).
struct Layout {
    std::ptrdiff_t dx, dy;
    std::array<std::ptrdiff_t, 4> c;
};

inline std::size_t workerRow(const Box& box, int y) {
    return static_cast<std::size_t>(box.t() - 1 - y) * box.w();
}

inline void unpack(const Box& box, const float* base, const Layout& l, std::vector<float>& rgb,
                   std::vector<float>& sourceAlpha, const std::function<bool()>& stopped) {
    if (l.c[3] >= 0) sourceAlpha.resize(static_cast<std::size_t>(box.w()) * box.h());
    for (int y = box.y(); y < box.t(); ++y) {
        if (stopped()) throw ck::Cancelled{};
        std::size_t p = workerRow(box, y);
        const float* row = base + (y - box.y()) * l.dy;
        for (int x = box.x(); x < box.r(); ++x, ++p) {
            const float* pixel = row + (x - box.x()) * l.dx;
            const float alpha = l.c[3] < 0 ? 1.0f : pixel[l.c[3]];
            if (l.c[3] >= 0) sourceAlpha[p] = alpha;
            for (int k = 0; k < 3; ++k)
                rgb[3 * p + k] = (alpha != 0.0f && l.c[k] >= 0) ? pixel[l.c[k]] / alpha : 0.0f;
        }
    }
}

inline void pack(const Box& box, float* base, const Layout& l, const std::vector<float>& rgba,
                 const std::vector<float>& sourceAlpha, const std::function<bool()>& stopped) {
    for (int y = box.y(); y < box.t(); ++y) {
        if (stopped()) throw ck::Cancelled{};
        std::size_t p = workerRow(box, y);
        float* row = base + (y - box.y()) * l.dy;
        for (int x = box.x(); x < box.r(); ++x, ++p) {
            float* pixel = row + (x - box.x()) * l.dx;
            const float alpha = rgba[4 * p + 3] * (sourceAlpha.empty() ? 1.0f : sourceAlpha[p]);
            for (int k = 0; k < 3; ++k)
                if (l.c[k] >= 0) pixel[l.c[k]] = rgba[4 * p + k] * alpha;
            if (l.c[3] >= 0) pixel[l.c[3]] = alpha;
        }
    }
}
}  // namespace ck_nuke
