#include "core/status.h"

#include <algorithm>
#include <cstring>

namespace movin {
    namespace {
        // Longest name or message MOVIN Studio takes, in bytes.
        constexpr std::size_t text_limit = 256;

        struct writer {
            std::vector<std::uint8_t> bytes;

            void text(std::string_view value) {
                // Cut between characters, not inside one.
                auto length = std::min(value.size(), text_limit);
                while (length < value.size() && length > 0 && (static_cast<std::uint8_t>(value[length]) & 0xC0) == 0x80) {
                    length--;
                }
                bytes.insert(bytes.end(), value.begin(), value.begin() + length);
                bytes.resize((bytes.size() + 4) & ~std::size_t{3}, 0);
            }

            void integer(std::int32_t value) {
                auto bits = static_cast<std::uint32_t>(value);
                for (auto shift : {24, 16, 8, 0}) {
                    bytes.push_back(static_cast<std::uint8_t>(bits >> shift));
                }
            }

            void real(float value) {
                std::int32_t bits;
                std::memcpy(&bits, &value, sizeof bits);
                integer(bits);
            }
        };
    }

    status_request read_status_request(osc_reader& r) {
        if (r.text() != ",si") {
            throw rejected("Status request has unexpected argument types");
        }
        status_request request;
        request.token = std::string(r.text());
        request.port = r.integer();
        auto hex = [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); };
        if (request.token.size() != 32 || !std::all_of(request.token.begin(), request.token.end(), hex)) {
            throw rejected("Status request token is not valid");
        }
        if (request.port < 1 || request.port > 65535) {
            throw rejected("Status request reply port is out of range");
        }
        if (!r.done()) {
            throw rejected("Status request has trailing bytes");
        }
        return request;
    }

    std::vector<std::uint8_t> write_status(const status_reply& s) {
        writer w;
        w.text(status_address);
        w.text(",sisiiifffis");
        w.text(s.token);
        // Version of this layout.
        w.integer(1);
        w.text(s.target);
        w.integer(s.bones);
        w.integer(s.matched);
        w.integer(s.missing);
        w.real(s.received);
        w.real(s.applied);
        w.real(s.age);
        w.integer(s.same_source ? 1 : 0);
        w.text(s.error);
        return std::move(w.bytes);
    }

    void rate::add(double at) {
        times.push_back(at);
        while (times.front() <= at - 1) {
            times.pop_front();
        }
    }

    float rate::per_second(double now) const {
        return static_cast<float>(std::count_if(times.begin(), times.end(), [&](double t) { return t > now - 1; }));
    }
}
