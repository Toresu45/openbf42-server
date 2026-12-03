// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "network_bitstream.hpp"
#include <array>
#include <cstdint>
#include <optional>

namespace bf::net {

struct PlayerControlFrame {
    uint32_t sequence{};
    std::array<uint16_t,6> axes{};
    uint32_t buttons{};
};

struct PlayerActionBlock {
    static constexpr unsigned maxActions = 3;
    std::array<PlayerControlFrame,maxActions> frames{};
    unsigned count{};
};

// Reads only the action-manager body. Works at an arbitrary offset inside a
// demultiplexed game packet. On failure the parent cursor stays unchanged.
PlayerActionBlock readPlayerActions(NetworkBitReader& stream);
size_t playerActionBodyBytes(unsigned count);

// Axis values in hundredths, as produced by BF1942's server conversion.
struct ServerControls {
    std::optional<uint32_t> sequence;
    std::array<int16_t,6> axes{};
    uint32_t buttons{};
};

struct InputCounters {
    uint64_t accepted{}, redundant{}, late{}, ahead{}, consumed{}, neutral{};
};

// One instance per admitted player binding and map generation. Only the server
// clock calls step(). Supplying an action never runs a simulation update.
class PlayerInputWindow {
public:
    explicit PlayerInputWindow(uint32_t firstSequence = 0) : next_(firstSequence) {}
    void submit(const PlayerActionBlock& block);
    ServerControls step();
    const InputCounters& counters() const { return counters_; }
    static constexpr uint32_t capacity = 8;
private:
    std::array<std::optional<PlayerControlFrame>,capacity> pending_{};
    uint32_t next_{}, idleTicks_{};
    unsigned pendingCount_{};
    InputCounters counters_;
};

}
