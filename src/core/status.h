#pragma once

#include "core/osc.h"

#include <cstdint>
#include <deque>
#include <string>
#include <vector>

namespace movin {
    inline constexpr std::string_view status_request_address = "/MOVIN/MotionBuilder/Status/Request";
    inline constexpr std::string_view status_address = "/MOVIN/MotionBuilder/Status";

    // MOVIN Studio asking how its stream is doing here.
    struct status_request {
        // Names the request; the answer carries it back.
        std::string token;
        // UDP port at the sender's address that waits for the answer.
        int port;
    };

    // Reads the rest of a status request whose address has just been read.
    status_request read_status_request(osc_reader& r);

    // The answer, as MOVIN Studio's streaming panel shows it.
    struct status_reply {
        std::string token;
        // Top of the skeleton the stream moves, empty while it moves none, and how many
        // bones that skeleton has.
        std::string target;
        int bones;
        // Streamed bones that move a bone of the target, and those that have none to move.
        int matched;
        int missing;
        // Frames per second that arrived, and that went on to the skeleton: fewer when the
        // device is not live.
        float received;
        float applied;
        // Seconds since the last frame, -1 before the first.
        float age;
        // Whether that frame came from where the request came from.
        bool same_source;
        // Why the last dropped datagram was dropped.
        std::string error;
    };

    // The whole datagram to send back.
    std::vector<std::uint8_t> write_status(const status_reply& s);

    // How often something happens, from the times it happened at.
    class rate {
        std::deque<double> times;

    public:
        void add(double at);
        // How many of the times fall within the second before `now`.
        float per_second(double now) const;
    };
}
