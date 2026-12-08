#include "core/assembler.h"

#include <algorithm>
#include <iterator>
#include <set>

namespace movin {
    namespace {
        constexpr double chunk_lifetime = 0.5;
        constexpr double restart_silence = 1.0;
        constexpr double takeover_silence = 2.0;
        constexpr std::size_t buffer_limit = 8;
    }

    void assembler::expire(double now) {
        for (auto i = buffers.begin(); i != buffers.end();) {
            i = now - i->second.time >= chunk_lifetime ? buffers.erase(i) : std::next(i);
        }
    }

    std::optional<frame> assembler::add(std::uint64_t from, chunk c, double now) {
        expire(now);
        std::optional<frame> result;
        auto same = following && from == sender;
        auto quiet = now - last_time;
        auto ordered = c.frame > last_frame || (c.frame < last_frame && quiet >= restart_silence);
        auto available = !following || same || quiet >= takeover_silence;
        if (available && (!same || ordered)) {
            auto key = std::make_pair(from, c.frame);
            auto found = buffers.find(key);
            if (found == buffers.end()) {
                if (buffers.size() >= buffer_limit) {
                    buffers.erase(std::min_element(buffers.begin(), buffers.end(),
                        [](const auto& a, const auto& b) { return a.second.time < b.second.time; }));
                }
                found = buffers.emplace(key, pending{now, c.stamp, c.actor, c.count, c.total, {}}).first;
            }
            auto& buffer = found->second;
            if (buffer.stamp != c.stamp || buffer.actor != c.actor || buffer.count != c.count || buffer.total != c.total) {
                buffers.erase(found);
                throw rejected("Motion chunks of one frame disagree about the frame");
            }
            // A repeated datagram keeps the chunk that arrived first.
            buffer.chunks.emplace(c.at, std::move(c.bones));

            if (static_cast<int>(buffer.chunks.size()) == buffer.count) {
                frame f{std::move(buffer.stamp), std::move(buffer.actor), c.frame, {}};
                for (auto& [at, bones] : buffer.chunks) {
                    std::move(bones.begin(), bones.end(), std::back_inserter(f.bones));
                }
                auto total = buffer.total;
                buffers.erase(found);

                std::set<int> indices;
                std::set<std::string_view> names;
                for (auto& b : f.bones) {
                    indices.insert(b.index);
                    names.insert(b.name);
                }
                if (static_cast<int>(f.bones.size()) != total) {
                    throw rejected("Motion frame bone count does not match its header");
                }
                if (indices.size() != f.bones.size() || names.size() != f.bones.size()) {
                    throw rejected("Motion frame repeats a bone index or name");
                }
                if (std::any_of(f.bones.begin(), f.bones.end(),
                    [&](const bone& b) { return b.parent != -1 && indices.count(b.parent) == 0; })) {
                    throw rejected("Motion frame is missing a parent bone");
                }
                std::sort(f.bones.begin(), f.bones.end(), [](const bone& a, const bone& b) { return a.index < b.index; });

                // Chunks of frames this one supersedes can never complete in order, and a
                // restarted stream or a new sender leaves nothing worth keeping.
                auto restarted = following && (!same || f.index <= last_frame);
                for (auto i = buffers.begin(); i != buffers.end();) {
                    auto stale = restarted || i->first.first != from || i->first.second <= f.index;
                    i = stale ? buffers.erase(i) : std::next(i);
                }
                following = true;
                sender = from;
                last_frame = f.index;
                last_time = now;
                result = std::move(f);
            }
        }
        return result;
    }
}
