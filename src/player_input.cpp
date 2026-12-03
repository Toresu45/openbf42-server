// SPDX-License-Identifier: GPL-3.0-or-later
#include "player_input.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace bf::net {

size_t playerActionBodyBytes(unsigned count) {
    if (count == 0) return 1;
    if (count > PlayerActionBlock::maxActions)
        throw std::invalid_argument("Invalid player action count");
    return (36 + 104 * count + 7) / 8;
}

PlayerActionBlock readPlayerActions(NetworkBitReader& stream) {
    auto cursor = stream;
    PlayerActionBlock block;
    block.count = cursor.readUnsigned(4);
    playerActionBodyBytes(block.count);
    const uint32_t first = block.count ? static_cast<uint32_t>(cursor.readSigned(32)) : 0;
    for (unsigned i = 0; i < block.count; ++i) {
        auto& frame = block.frames[i];
        frame.sequence = first + i;
        for (auto& axis : frame.axes) axis = static_cast<uint16_t>(cursor.readUnsigned(12));
        frame.buttons = cursor.readUnsigned(32);
    }
    stream = cursor;
    return block;
}

void PlayerInputWindow::submit(const PlayerActionBlock& block) {
    playerActionBodyBytes(block.count);
    for (unsigned i = 0; i < block.count; ++i) {
        const auto& frame = block.frames[i];
        uint32_t distance = frame.sequence - next_;
        if (distance >= 0x80000000u) {
            ++counters_.late;
            continue;
        }
        // A sender may resume numbering after a long outage or pause numbering
        // while idle. Already elapsed neutral ticks can retire missing indices.
        if (distance >= capacity && !pendingCount_ && distance - (capacity - 1) <= idleTicks_) {
            const uint32_t skipped = std::min(distance, idleTicks_);
            next_ += skipped;
            idleTicks_ -= skipped;
            distance -= skipped;
        }
        if (distance >= capacity) {
            ++counters_.ahead;
            continue;
        }
        auto& slot = pending_[frame.sequence % capacity];
        if (slot) {
            ++counters_.redundant;
            continue;
        }
        slot = frame;
        ++pendingCount_;
        ++counters_.accepted;
    }
}

ServerControls PlayerInputWindow::step() {
    if (!pendingCount_) {
        if (idleTicks_ < 0x7fffffffu - capacity) ++idleTicks_;
        ++counters_.neutral;
        return {};
    }
    // Spend only neutral ticks that already happened. Stop at the first
    // pending frame, even when a more recent action has also arrived.
    while (idleTicks_ && !pending_[next_ % capacity]) {
        ++next_;
        --idleTicks_;
    }
    idleTicks_ = 0;
    auto& slot = pending_[next_++ % capacity];
    if (!slot) {
        ++counters_.neutral;
        return {};
    }
    ServerControls controls;
    controls.sequence = slot->sequence;
    // originalServerActionInput in OpenBF42: the network word supplies
    // controls 8..33. The additional retail high button word is absent.
    controls.buttons = slot->buttons & 0x03ffffffu;
    for (size_t i = 0; i < controls.axes.size(); ++i) {
        const double ratio = double(slot->axes[i]) / 4095.0;
        const float decoded = float(16.0 * std::fma(2.0, ratio, -1.0));
        const float truncated = float(int32_t(100.f * decoded));
        controls.axes[i] = int16_t(0.5f + truncated);
    }
    slot.reset();
    --pendingCount_;
    ++counters_.consumed;
    return controls;
}

}
