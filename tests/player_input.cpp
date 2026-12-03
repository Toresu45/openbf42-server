// SPDX-License-Identifier: GPL-3.0-or-later
#include "player_input.hpp"
#include "network_read_error.hpp"
#include <iostream>
#include <stdexcept>

using namespace bf::net;
namespace {
void check(bool ok, const char* message) { if (!ok) throw std::runtime_error(message); }
PlayerActionBlock action(uint32_t sequence, uint32_t buttons=1) {
    PlayerActionBlock block;
    block.count = 1;
    block.frames[0] = {sequence, {0,2047,4095,0,2047,4095}, buttons};
    return block;
}

void testWireCursor() {
    NetworkBitWriter wire(64);
    wire.writeUnsigned(5,3);
    wire.writeUnsigned(1,4);
    wire.writeSigned(-1,32);
    for (auto raw : {0,2047,4095,0,2047,4095}) wire.writeUnsigned(raw,12);
    wire.writeUnsigned(0xffffffffu,32);
    wire.writeUnsigned(83,7);
    NetworkBitReader reader(wire.data(), wire.byteSize(), wire.bitSize());
    check(reader.readUnsigned(3) == 5, "prefix");
    const auto block = readPlayerActions(reader);
    check(reader.readUnsigned(7) == 83 && !reader.remainingBits(), "manager boundary");
    PlayerInputWindow window(UINT32_MAX);
    window.submit(block);
    const auto applied = window.step();
    check(applied.sequence == UINT32_MAX && applied.buttons == 0x03ffffffu, "signed sequence and canonical buttons");
    check(applied.axes[0] == -1599 && applied.axes[1] == 0 && applied.axes[2] == 1600, "axis quantization");
    window.submit(action(0));
    check(window.step().sequence == 0, "sequence wrap");
    NetworkBitWriter empty(2);
    empty.writeUnsigned(0,4);
    empty.writeUnsigned(5,3);
    NetworkBitReader emptyReader(empty.data(),empty.byteSize(),empty.bitSize());
    window.submit(readPlayerActions(emptyReader));
    check(emptyReader.readUnsigned(3)==5 && !window.step().sequence, "empty action manager");
    NetworkBitReader truncated(wire.data(),wire.byteSize(),3,139);
    try { readPlayerActions(truncated); throw std::logic_error("accepted short body"); }
    catch (const NetworkReadError&) { check(truncated.position()==0, "partial decode consumed input"); }
}

void testServerClock() {
    PlayerInputWindow window;
    window.submit(action(2));
    window.submit(action(0));
    window.submit(action(0,4));
    window.submit(action(99));
    window.submit(action(1));
    for (uint32_t seq=0; seq<3; ++seq) {
        const auto controls = window.step();
        check(controls.sequence == seq && controls.buttons == 1, "duplicate edit, order or tick cost");
    }
    window.submit(action(0));
    const auto neutral = window.step();
    check(!neutral.sequence && neutral.buttons == 0 && neutral.axes == std::array<int16_t,6>{}, "latching during loss");
    const auto& counts = window.counters();
    check(counts.accepted == 3 && counts.consumed == 3 && counts.late == 1 &&
          counts.redundant == 1 && counts.ahead == 1, "dispositions");
    window.submit(action(5));
    check(!window.step().sequence && window.step().sequence == 5, "gap uses elapsed neutral ticks");
    for(int i=0;i<100;++i) window.step();
    window.submit(action(106));
    check(window.step().sequence == 106, "resume after long loss");
    for(int i=0;i<100;++i) window.step();
    window.submit(action(107));
    check(window.step().sequence == 107, "resume after paused sender");
    window.submit(action(116));
    check(!window.step().sequence, "idle time cannot be banked after consuming input");
}
}

int main() try {
    testWireCursor();
    testServerClock();
    std::cout << "PASS player input cursor, quantization, ordering, pacing, loss and wrap\n";
    return 0;
} catch(const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
