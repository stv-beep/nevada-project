#pragma once
#include <algorithm>

struct StereoPeak {
    float left = 0;
    float right = 0;

    void include(StereoPeak other) {
        left = std::max(left, other.left);
        right = std::max(right, other.right);
    }

    bool clipped() const { return left > 1.0f || right > 1.0f; }
};
