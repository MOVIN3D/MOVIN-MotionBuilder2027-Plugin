#pragma once

#include "core/osc.h"

#include <string>
#include <vector>

namespace movin {
    struct vec3 {
        float x, y, z;
    };

    struct quat {
        float x, y, z, w;
    };

    // One bone as MOVIN Studio sends it: a local transform under `parent`.
    struct bone {
        // Studio's own bone numbering. It has gaps when Studio leaves the fingers out.
        int index;
        // `index` of the parent bone, -1 for a root. Always lower than `index`.
        int parent;
        std::string name;
        vec3 position;
        // Local rotation of the rest pose, and of this frame. Both unit length.
        quat rest;
        quat rotation;
        vec3 scale;
    };

    // One /MOVIN/Frame message. Studio splits a frame into chunks that each fit a datagram.
    struct chunk {
        std::string stamp;
        std::string actor;
        int frame;
        // Number of chunks in the frame, and which of them this is.
        int count;
        int at;
        // Number of bones in the whole frame.
        int total;
        std::vector<bone> bones;
    };

    inline constexpr std::string_view frame_address = "/MOVIN/Frame";

    // Reads the rest of a /MOVIN/Frame message whose address has just been read.
    chunk read_chunk(osc_reader& r);
}
