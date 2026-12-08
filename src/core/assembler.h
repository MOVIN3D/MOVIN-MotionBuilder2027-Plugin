#pragma once

#include "core/frame.h"

#include <cstdint>
#include <map>
#include <optional>
#include <utility>

namespace movin {
    // A whole motion frame: every bone, ordered by `bone::index`, parents before children.
    struct frame {
        std::string stamp;
        std::string actor;
        int index;
        std::vector<bone> bones;
    };

    // Joins chunks into frames and keeps frames in order.
    //
    // Follows one sender at a time and hands out each frame index once, in increasing
    // order. A lower index is taken as a restarted stream once the sender has been quiet
    // for a second; another sender takes over after two seconds of silence. These rules
    // match the other MOVIN receivers.
    class assembler {
        struct pending {
            double time;
            std::string stamp;
            std::string actor;
            int count;
            int total;
            std::map<int, std::vector<bone>> chunks;
        };

        std::map<std::pair<std::uint64_t, int>, pending> buffers;
        bool following = false;
        std::uint64_t sender = 0;
        int last_frame = -1;
        double last_time = 0;

        void expire(double now);

    public:
        // Returns the frame this chunk completes, if it completes one. `sender` identifies
        // the source endpoint; `now` is in seconds on any monotonic clock.
        std::optional<frame> add(std::uint64_t sender, chunk c, double now);
    };
}
