#include "core/frame.h"

#include <cmath>

namespace movin {
    namespace {
        constexpr std::string_view header_tags = ",ssiiiii";
        constexpr std::string_view bone_tags = "iisffffffffffffff";
        constexpr int bone_limit = 4096;

        int integer(osc_reader& r, int minimum, int maximum, const char* what) {
            auto value = r.integer();
            if (value < minimum || value > maximum) {
                throw rejected(what);
            }
            return value;
        }

        std::string text(osc_reader& r, const char* what) {
            auto value = r.text();
            if (value.empty()) {
                throw rejected(what);
            }
            return std::string(value);
        }

        float real(osc_reader& r) {
            auto value = r.real();
            if (!std::isfinite(value)) {
                throw rejected("Bone transform is not finite");
            }
            return value;
        }

        vec3 vector(osc_reader& r) {
            auto x = real(r);
            auto y = real(r);
            auto z = real(r);
            return {x, y, z};
        }

        quat rotation(osc_reader& r) {
            auto x = real(r);
            auto y = real(r);
            auto z = real(r);
            auto w = real(r);
            auto norm = std::sqrt(x * x + y * y + z * z + w * w);
            if (norm < 1e-6f) {
                throw rejected("Bone rotation has zero length");
            }
            return {x / norm, y / norm, z / norm, w / norm};
        }
    }

    chunk read_chunk(osc_reader& r) {
        auto tags = r.text();
        auto valid = tags.size() >= header_tags.size()
            && tags.substr(0, header_tags.size()) == header_tags
            && (tags.size() - header_tags.size()) % bone_tags.size() == 0;
        for (auto i = header_tags.size(); valid && i < tags.size(); i += bone_tags.size()) {
            valid = tags.substr(i, bone_tags.size()) == bone_tags;
        }
        if (!valid) {
            throw rejected("Motion frame has unexpected argument types");
        }

        chunk c;
        c.stamp = text(r, "Motion frame has no timestamp");
        c.actor = text(r, "Motion frame has no actor name");
        c.frame = integer(r, 0, INT32_MAX, "Motion frame index is negative");
        c.count = integer(r, 1, bone_limit, "Motion frame chunk count is out of range");
        c.at = integer(r, 0, c.count - 1, "Motion frame chunk index is out of range");
        c.total = integer(r, c.count, bone_limit, "Motion frame bone count is out of range");
        auto size = integer(r, 1, c.total, "Motion chunk bone count is out of range");
        if (static_cast<std::size_t>(size) != (tags.size() - header_tags.size()) / bone_tags.size()) {
            throw rejected("Motion chunk bone count does not match its arguments");
        }

        c.bones.reserve(size);
        for (auto i = 0; i < size; i++) {
            bone b;
            b.index = integer(r, 0, bone_limit - 1, "Bone index is out of range");
            b.parent = integer(r, -1, b.index - 1, "Bone parent does not precede the bone");
            b.name = text(r, "Bone has no name");
            b.position = vector(r);
            b.rest = rotation(r);
            b.rotation = rotation(r);
            b.scale = vector(r);
            c.bones.push_back(std::move(b));
        }
        if (!r.done()) {
            throw rejected("Motion frame has trailing bytes");
        }
        return c;
    }
}
