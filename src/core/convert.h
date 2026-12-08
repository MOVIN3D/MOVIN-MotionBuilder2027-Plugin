#pragma once

#include "core/assembler.h"

namespace movin {
    // MOVIN Studio streams Unity space: left-handed, metres. MotionBuilder is right-handed,
    // centimetres. Both are Y-up, so mirroring X is the whole change of handedness.
    inline vec3 to_mobu(vec3 p) {
        return {-p.x * 100, p.y * 100, p.z * 100};
    }

    inline quat to_mobu(quat q) {
        return {q.x, -q.y, -q.z, q.w};
    }

    inline void to_mobu(frame& f) {
        for (auto& b : f.bones) {
            b.position = to_mobu(b.position);
            b.rest = to_mobu(b.rest);
            b.rotation = to_mobu(b.rotation);
        }
    }
}
