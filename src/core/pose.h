#pragma once

#include "core/frame.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace movin {
    // a * b turns by b first, then by a.
    inline quat operator*(quat a, quat b) {
        return {
            a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
            a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
            a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w,
            a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
    }

    // The opposite turn, for a unit quaternion.
    inline quat conjugate(quat q) {
        return {-q.x, -q.y, -q.z, q.w};
    }

    inline vec3 rotate(quat q, vec3 v) {
        auto r = q * quat{v.x, v.y, v.z, 0} * conjugate(q);
        return {r.x, r.y, r.z};
    }

    // The order a rotation's three angles apply in, first axis first.
    enum class turn_order { xyz, xzy, yzx, yxz, zxy, zyx };

    // The angles in degrees about X, Y and Z that make up `q` when they apply in `order`.
    // MotionBuilder's own conversion handles only two of the six orders.
    inline std::array<double, 3> euler(quat q, turn_order order) {
        // The axes in the order they apply.
        std::array<int, 3> axes = {0, 1, 2};
        switch (order) {
            case turn_order::xyz:
                break;
            case turn_order::xzy:
                axes = {0, 2, 1};
                break;
            case turn_order::yzx:
                axes = {1, 2, 0};
                break;
            case turn_order::yxz:
                axes = {1, 0, 2};
                break;
            case turn_order::zxy:
                axes = {2, 0, 1};
                break;
            case turn_order::zyx:
                axes = {2, 1, 0};
                break;
        }
        auto [first, middle, last] = axes;
        // Whether the order runs the way x-y-z does or against it; against it the signs flip.
        auto way = (middle - first + 3) % 3 == 1 ? 1.0 : -1.0;
        double x = q.x, y = q.y, z = q.z, w = q.w;
        double m[3][3] = {
            {1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)},
            {2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)},
            {2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)}};
        std::array<double, 3> angles = {0, 0, 0};
        auto sine = std::clamp(-way * m[last][first], -1.0, 1.0);
        angles[middle] = std::asin(sine);
        if (std::abs(sine) < 0.9999999) {
            angles[first] = std::atan2(way * m[last][middle], m[last][last]);
            angles[last] = std::atan2(way * m[middle][first], m[first][first]);
        }
        else {
            // The first and last axes line up: the whole turn about them goes to the first.
            angles[first] = std::atan2(-way * m[middle][last], m[middle][middle]);
        }
        auto degrees = 180 / 3.14159265358979323846;
        return {angles[0] * degrees, angles[1] * degrees, angles[2] * degrees};
    }

    // Where in `bones` each bone's parent is, -1 for a root. `bones` is ordered by index, as
    // the assembler leaves a frame.
    template <typename bones_type>
    std::vector<int> parents(const bones_type& bones) {
        std::vector<int> above;
        for (auto& b : bones) {
            auto parent = std::lower_bound(bones.begin(), bones.end(), b.parent, [](const auto& candidate, int index) { return candidate.index < index; });
            above.push_back(parent != bones.end() && parent->index == b.parent ? static_cast<int>(parent - bones.begin()) : -1);
        }
        return above;
    }

    // Each bone's rotation under the nearest bone above it that is driven, or in the
    // sender's world when none is. A receiver that drives only some of the bones leaves the
    // others where they are, so what those carry has to reach the next driven bone.
    inline std::vector<quat> turns(const std::vector<bone>& bones, const std::vector<int>& above, const std::vector<bool>& driven) {
        std::vector<quat> under;
        for (std::size_t i = 0; i < bones.size(); i++) {
            auto direct = above[i] < 0 || driven[above[i]];
            under.push_back(direct ? bones[i].rotation : under[above[i]] * bones[i].rotation);
        }
        return under;
    }

    // Where a bone is in the sender's world.
    inline vec3 world_position(const std::vector<bone>& bones, const std::vector<int>& above, std::size_t at) {
        auto p = bones[at].position;
        for (auto a = above[at]; a >= 0; a = above[a]) {
            auto& up = bones[a];
            auto turned = rotate(up.rotation, {up.scale.x * p.x, up.scale.y * p.y, up.scale.z * p.z});
            p = {up.position.x + turned.x, up.position.y + turned.y, up.position.z + turned.z};
        }
        return p;
    }
}
