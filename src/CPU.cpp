#include "../include/CPU.hpp"
#include "../include/Bus.hpp"
#include <bit>

static constexpr uint16_t IE_addr = 0xFFFF;
static constexpr uint16_t IF_addr = 0xFF0F;

CPU::CPU(Bus &bus) : m_bus(bus) {}

CPU::~CPU() = default;

uint8_t CPU::handleInterrupts() {
    // Disable further interrupts
    IME = false;
    imeScheduled = false;

    // Highest-priority pending interrupt (lowest set bit: 0..4)
    const auto bit = static_cast<uint8_t>(std::countr_zero(pending));

    // Acknowledge by clearing only that single bit in IF (0xFF0F)
    m_bus.write(IF_addr, static_cast<uint8_t>(m_IF & ~(1u << bit)));

    // Jump to interrupt handler
    SP -= 2;
    m_bus.write16(SP, PC);
    PC = 0x0040 + (bit * 8);
    return 20;
}

void CPU::haltBugHandler() {
    // HALT bug: fail to increment PC for this single byte fetch
    if (haltBug) haltBug = false;
    else PC++;
}

uint8_t CPU::fetch8() {
    const uint8_t opcode = m_bus.read(PC);
    haltBugHandler();
    return opcode;
}

uint16_t CPU::fetch16() {
    const uint8_t lo = fetch8();
    const uint8_t high = fetch8();
    return static_cast<uint16_t>((high << 8) | lo);
}

uint8_t CPU::step() {
    // 1. Sample interrupt state before doing anything
    m_IE = m_bus.read(IE_addr);
    m_IF = m_bus.read(IF_addr);
    pending = m_IE & m_IF & 0x1F;

    // 2. Any pending interrupt wakes the CPU from HALT (even if IME is false)
    if (pending != 0) {
        halted = false;
    }

    // 3. Service interrupt if master switch is enabled
    if (IME && pending != 0) {
        return handleInterrupts();
    }

    // 4. If still halted, burn 1 M-cycle (4 T-cycles) and do nothing
    if (halted) {
        return 4;
    }

    // 5. Snapshot EI delay before executing the next instruction
    const bool enableImeAfter = imeScheduled;
    uint8_t extraCycles = 0;

    // 6. Fetch, decode, and execute
    const uint8_t opcode = m_bus.read(PC);
    // HALT bug: fail to increment PC for this single byte fetch
    if (haltBug) haltBug = false;
    else PC++;

    uint8_t cycles;

    if (opcode != 0xCB) {
        const auto& entry = baseTable[opcode];
        (this->*entry.execute)();
        cycles = entry.ticks;
    } else {
        const uint8_t cb_opcode = m_bus.read(PC);
        // HALT bug: fail to increment PC for this single byte fetch
        if (haltBug) haltBug = false;
        else PC++;

        const auto& entry = cb_baseTable[cb_opcode];
        (this->*entry.execute)();
        cycles = entry.ticks;
    }

    // 7. Apply delayed EI (unless DI canceled imeScheduled during this step)
    if (enableImeAfter && imeScheduled) {
        IME = true;
        imeScheduled = false;
    }

    return static_cast<uint8_t>(cycles + extraCycles);
}

uint8_t CPU::execute(const uint8_t opcode) {
    const uint8_t x = (opcode >> 6) & 0x03;
    const uint8_t y = (opcode >> 3) & 0x07;
    const uint8_t z = opcode & 0x07;
    const uint8_t p = y >> 1;
    const uint8_t q = y & 0x01;

    //working on this
}

uint8_t CPU::executeCB(const uint8_t opcode) {
    const uint8_t x = (opcode >> 6) & 0x03;
    const uint8_t y = (opcode >> 3) & 0x07;
    const uint8_t z = opcode & 0x07;

    const uint8_t val = read_r(z);

    switch (x) {
        case 0: write_r(z, exec_rot_shift(y, val)); break; // RLC..SRL
        case 1: alu_bit(y, val); break;                    // BIT y, r[z] (no write-back)
        case 2: write_r(z, val & ~static_cast<uint8_t>(1u << y)); break;       // RES y, r[z]
        case 3: write_r(z, val | static_cast<uint8_t>(1u << y)); break;        // SET y, r[z]
        default: throw std::runtime_error("Invalid instruction");
    }

    if (z == 6 && x == 1) return 12;
    else if (z == 6) return 16;
    else return 8;
}

uint16_t CPU::getAF() const {
    return static_cast<uint16_t>((static_cast<uint16_t>(A) << 8) | F);
}

void CPU::setAF(const uint16_t val) {
    A = static_cast<uint8_t>(val >> 8);
    F = static_cast<uint8_t>(val & 0xF0); // Lower 4 bits of F are always 0
}

uint16_t CPU::getBC() const {
    return static_cast<uint16_t>((static_cast<uint16_t>(B) << 8) | C);
}

void CPU::setBC(const uint16_t val) {
    B = static_cast<uint8_t>(val >> 8);
    C = static_cast<uint8_t>(val & 0xFF);
}

uint16_t CPU::getDE() const {
    return static_cast<uint16_t>((static_cast<uint16_t>(D) << 8) | E);
}

void CPU::setDE(const uint16_t val) {
    D = static_cast<uint8_t>(val >> 8);
    E = static_cast<uint8_t>(val & 0xFF);
}

uint16_t CPU::getHL() const {
    return static_cast<uint16_t>((static_cast<uint16_t>(H) << 8) | L);
}

void CPU::setHL(const uint16_t val) {
    H = static_cast<uint8_t>(val >> 8);
    L = static_cast<uint8_t>(val & 0xFF);
}
