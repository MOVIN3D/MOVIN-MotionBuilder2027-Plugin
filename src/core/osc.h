#pragma once

#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string_view>

namespace movin {
    // A datagram that is not a valid packet. Datagrams come from the network, so this is
    // an expected input, not a bug: the receiver drops the packet and reports the reason.
    struct rejected : std::runtime_error {
        using std::runtime_error::runtime_error;
    };

    // Reads the fields of one OSC message in order. Every read throws `rejected` instead
    // of running past the end of the datagram.
    class osc_reader {
        const std::uint8_t* data;
        std::size_t size;
        std::size_t at = 0;

        std::uint32_t word();

    public:
        osc_reader(const std::uint8_t* data, std::size_t size) : data(data), size(size) {}

        // NUL-terminated, padded to four bytes. The view points into the datagram.
        std::string_view text();
        std::int32_t integer();
        float real();
        bool done() const { return at == size; }
    };
}
