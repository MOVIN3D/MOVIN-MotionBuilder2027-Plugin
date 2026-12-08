#include "core/osc.h"

#include <cstring>

namespace movin {
    std::uint32_t osc_reader::word() {
        if (size - at < 4) {
            throw rejected("OSC number is truncated");
        }
        auto p = data + at;
        at += 4;
        // OSC numbers are big-endian.
        return std::uint32_t{p[0]} << 24 | std::uint32_t{p[1]} << 16 | std::uint32_t{p[2]} << 8 | std::uint32_t{p[3]};
    }

    std::string_view osc_reader::text() {
        auto begin = reinterpret_cast<const char*>(data + at);
        auto end = static_cast<const char*>(std::memchr(begin, 0, size - at));
        if (end == nullptr) {
            throw rejected("OSC string is not terminated");
        }
        auto length = static_cast<std::size_t>(end - begin);
        auto next = at + ((length + 4) & ~std::size_t{3});
        if (next > size) {
            throw rejected("OSC string padding is truncated");
        }
        at = next;
        return {begin, length};
    }

    std::int32_t osc_reader::integer() {
        return static_cast<std::int32_t>(word());
    }

    float osc_reader::real() {
        auto bits = word();
        float value;
        std::memcpy(&value, &bits, sizeof value);
        return value;
    }
}
