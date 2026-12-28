#include "../include/CPU.hpp"
#include "../include/Bus.hpp"
#include <bit>
#include <stdexcept>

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
    push16(PC);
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

    // 6. Fetch, decode, and execute
    currentOpcode = fetch8();

    if (currentOpcode != 0xCB) {
        cycles = execute(currentOpcode);
    } else {
        currentOpcode = fetch8();
        cycles = executeCB(currentOpcode);
    }

    // 7. Apply delayed EI (unless DI canceled imeScheduled during this step)
    if (enableImeAfter && imeScheduled) {
        IME = true;
        imeScheduled = false;
    }

    return static_cast<uint8_t>(cycles);
}

uint8_t CPU::execute(const uint8_t opcode) {
    const uint8_t x = (opcode >> 6) & 0x03;
    const uint8_t y = (opcode >> 3) & 0x07;
    const uint8_t z = opcode & 0x07;
    const uint8_t p = y >> 1;
    const uint8_t q = y & 0x01;

    switch (x) {
        // Quadrant 0 (0x00 - 0x3F): Misc, 16-bit LD/ALU, JR, 8-bit INC/DEC/LD
        case 0: {
            switch (z) {
                case 0: { // Relative jumps & misc
                    switch (y) {
                        case 0: return 4; // NOP
                        case 1: { // LD (a16), SP
                            const uint16_t addr = fetch16();
                            m_bus.write16(addr, SP);
                            return 20;
                        }
                        case 2: { // STOP 0 (2-byte instruction on SM83)
                            (void)fetch8();
                            return 4;
                        }
                        case 3: { // JR e8
                            const auto offset = static_cast<int8_t>(fetch8());
                            PC = static_cast<uint16_t>(PC + offset);
                            return 12;
                        }
                        default: { // JR cc[y-4], e8
                            const auto offset = static_cast<int8_t>(fetch8());
                            if (check_cc(static_cast<uint8_t>(y - 4))) {
                                PC = static_cast<uint16_t>(PC + offset);
                                return 12;
                            }
                            return 8;
                        }
                    }
                }

                case 1: { // 16-bit LD rp[p], d16 and ADD HL, rp[p]
                    if (q == 0) {
                        write_rp(p, fetch16());
                        return 12;
                    } else {
                        alu_add_hl(read_rp(p));
                        return 8;
                    }
                }

                case 2: { // Indirect A loads: (BC), (DE), (HL+), (HL-)
                    uint16_t addr;
                    switch (p) {
                        case 0: {
                            addr = getBC();
                            break;
                        }
                        case 1: {
                            addr = getDE();
                            break;
                        }
                        case 2: {
                            addr = getHL();
                            setHL(static_cast<uint16_t>(addr + 1));
                            break;
                        }
                        case 3: {
                            addr = getHL();
                            setHL(static_cast<uint16_t>(addr - 1));
                            break;
                        }
                        default: throw std::runtime_error("Invalid instruction");
                    }
                    if (q == 0) {
                        m_bus.write(addr, A);
                    } else {
                        A = m_bus.read(addr);
                    }
                    return 8;
                }

                case 3: { // 16-bit INC/DEC rp[p] (does not affect flags)
                    const uint16_t val = read_rp(p);
                    write_rp(p, static_cast<uint16_t>(q == 0 ? val + 1 : val - 1));
                    return 8;
                }

                case 4: { // INC r[y]
                    write_r(y, alu_inc8(read_r(y)));
                    return (y == 6) ? 12 : 4;
                }

                case 5: { // DEC r[y]
                    write_r(y, alu_dec8(read_r(y)));
                    return (y == 6) ? 12 : 4;
                }

                case 6: { // LD r[y], d8
                    write_r(y, fetch8());
                    return (y == 6) ? 12 : 8;
                }

                case 7: { // Rotates on A & flag/accumulator misc ops
                    switch (y) {
                        case 0: // RLCA
                        case 1: // RRCA
                        case 2: // RLA
                        case 3: // RRA
                            A = exec_rot_shift(y, A);
                            setFlag(Flag::Z, false); // Non-CB rotates always clear Z
                            return 4;
                        case 4: // DAA
                            alu_daa();
                            return 4;
                        case 5: // CPL (complement A)
                            A = static_cast<uint8_t>(~A);
                            setFlag(Flag::N, true);
                            setFlag(Flag::H, true);
                            return 4;
                        case 6: // SCF (set carry flag)
                            setFlag(Flag::N, false);
                            setFlag(Flag::H, false);
                            setFlag(Flag::C, true);
                            return 4;
                        case 7: // CCF (complement carry flag)
                            setFlag(Flag::N, false);
                            setFlag(Flag::H, false);
                            setFlag(Flag::C, !getFlag(Flag::C));
                            return 4;
                        default: throw std::runtime_error("Invalid instruction");
                    }
                }
                default: throw std::runtime_error("Invalid instruction");
            }
        }

        // Quadrant 1 (0x40 - 0x7F): 8-bit LD r[y], r[z] and HALT (0x76)
        case 1: {
            if (opcode == 0x76) { // HALT
                if (!IME && pending != 0) {
                    haltBug = true;
                } else {
                    halted = true;
                }
                return 4;
            }
            write_r(y, read_r(z));
            return (y == 6 || z == 6) ? 8 : 4;
        }


        // Quadrant 2 (0x80 - 0xBF): 8-bit ALU A, r[z]
        case 2: {
            alu_op(y, read_r(z));
            return (z == 6) ? 8 : 4;
        }


        // Quadrant 3 (0xC0 - 0xFF): Control flow, Stack, LDH, Imm ALU, RST
        case 3: {
            switch (z) {
                case 0: { // RET cc, LDH, ADD SP, LD HL, SP+e8
                    switch (y) {
                        case 0: case 1: case 2: case 3: // RET cc[y]
                            if (check_cc(y)) {
                                PC = pop16();
                                return 20;
                            }
                            return 8;
                        case 4: { // LDH (a8), A -> [0xFF00 + a8] = A
                            const auto addr = static_cast<uint16_t>(0xFF00 | fetch8());
                            m_bus.write(addr, A);
                            return 12;
                        }
                        case 5: { // ADD SP, e8
                            const auto offset = static_cast<int8_t>(fetch8());
                            SP = alu_add_sp_e8(offset);
                            return 16;
                        }
                        case 6: { // LDH A, (a8) -> A = [0xFF00 + a8]
                            const auto addr = static_cast<uint16_t>(0xFF00 | fetch8());
                            A = m_bus.read(addr);
                            return 12;
                        }
                        case 7: { // LD HL, SP+e8
                            const auto offset = static_cast<int8_t>(fetch8());
                            setHL(alu_add_sp_e8(offset));
                            return 12;
                        }
                        default: throw std::runtime_error("Invalid instruction");
                    }
                }

                case 1: { // POP rp2[p] and RET / RETI / JP HL / LD SP, HL
                    if (q == 0) {
                        write_rp2(p, pop16());
                        return 12;
                    } else {
                        switch (p) {
                            case 0: // RET
                                PC = pop16();
                                return 16;
                            case 1:
                                PC = pop16();
                                IME = true;
                                return 16; // RETI
                            case 2:  // JP (HL)
                                PC = getHL();
                                return 4;
                            case 3: // LD SP, HL
                                SP = getHL();
                                return 8;
                            default: throw std::runtime_error("Invalid instruction");
                        }
                    }
                }

                case 2: { // JP cc, LD (C)/A, LD (a16)/A
                    switch (y) {
                        case 0: case 1: case 2: case 3: { // JP cc[y], a16
                            const uint16_t target = fetch16();
                            if (check_cc(y)) {
                                PC = target;
                                return 16;
                            }
                            return 12;
                        }
                        case 4: // LD (0xFF00 + C), A
                            m_bus.write(static_cast<uint16_t>(0xFF00 | C), A);
                            return 8;
                        case 5: { // LD (a16), A
                            const uint16_t addr = fetch16();
                            m_bus.write(addr, A);
                            return 16;
                        }
                        case 6: // LD A, (0xFF00 + C)
                            A = m_bus.read(static_cast<uint16_t>(0xFF00 | C));
                            return 8;
                        case 7: { // LD A, (a16)
                            const uint16_t addr = fetch16();
                            A = m_bus.read(addr);
                            return 16;
                        }
                        default: throw std::runtime_error("Invalid instruction");
                    }
                }

                case 3: { // JP a16, DI, EI
                    switch (y) {
                        case 0: { // JP a16
                            PC = fetch16();
                            return 16;
                        }
                        case 6: { // DI
                            IME = false;
                            imeScheduled = false;
                            return 4;
                        }
                        case 7: { // EI
                            imeScheduled = true;
                            return 4;
                        }
                        default: break; // 0xCB handled in step(); 0xD3, 0xDB, 0xE3, 0xEB illegal
                    }
                    break;
                }
                case 4: { // CALL cc[y], a16
                    if (y < 4) {
                        const uint16_t target = fetch16();
                        if (check_cc(y)) {
                            push16(PC);
                            PC = target;
                            return 24;
                        }
                        return 12;
                    }
                    break; // 0xE4, 0xEC, 0xF4, 0xFC illegal
                }
                case 5: { // PUSH rp2[p] and CALL a16
                    if (q == 0) {
                        push16(read_rp2(p));
                        return 16;
                    } else if (p == 0) { // CALL a16 (0xCD)
                        const uint16_t target = fetch16();
                        push16(PC);
                        PC = target;
                        return 24;
                    }
                    break; // 0xDD, 0xED, 0xFD illegal
                }
                case 6: { // ALU A, d8
                    alu_op(y, fetch8());
                    return 8;
                }
                case 7: { // RST y * 8
                    push16(PC);
                    PC = static_cast<uint16_t>(y * 8);
                    return 16;
                }
                default: throw std::runtime_error("Invalid instruction");
            }
            break;
        }
        default: throw std::runtime_error("Invalid instruction");
    }
    throw std::runtime_error("Illegal SM83 opcode executed");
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

uint8_t CPU::read_r(const uint8_t index) const {
    switch (index) {
        case 0:
            return B;
        case 1:
            return C;
        case 2:
            return D;
        case 3:
            return E;
        case 4:
            return H;
        case 5:
            return L;
        case 6:
            return m_bus.read(getHL());
        case 7:
            return A;
        default:
            throw std::runtime_error("Invalid instruction");
    }
}

void CPU::write_r(const uint8_t index, const uint8_t value) {
    switch (index) {
        case 0:
            B = value;
            break;
        case 1:
            C = value;
            break;
        case 2:
            D = value;
            break;
        case 3:
            E = value;
            break;
        case 4:
            H = value;
            break;
        case 5:
            L = value;
            break;
        case 6:
            return m_bus.write(getHL(),value);
        case 7:
            A = value;
            break;
        default:
            throw std::runtime_error("Invalid instruction");
    }
}

void CPU::alu_bit(const uint8_t bit, const uint8_t val) {
    // Z = isZero, N = 0, H = 1, C = unchanged
    setFlag(Flag::H,true);
    setFlag(Flag::N,false);
    setFlag(Flag::Z, (val & (1u << bit)) ? false : true);
}

uint8_t CPU::exec_rot_shift(const uint8_t op, const uint8_t val) {
    const auto oldCarry = static_cast<uint8_t>(getFlag(Flag::C));
    uint8_t res;
    uint8_t newCarry;

    switch (op & 0x07) {
        case 0: // RLC: Rotate Left Circular
            newCarry = (val >> 7) & 0x01;
            res = static_cast<uint8_t>((val << 1) | newCarry);
            break;

        case 1: // RRC: Rotate Right Circular
            newCarry = val & 0x01;
            res = static_cast<uint8_t>((val >> 1) | (newCarry << 7));
            break;

        case 2: // RL: Rotate Left through Carry
            newCarry = (val >> 7) & 0x01;
            res = static_cast<uint8_t>((val << 1) | oldCarry);
            break;

        case 3: // RR: Rotate Right through Carry
            newCarry = val & 0x01;
            res = static_cast<uint8_t>((val >> 1) | (oldCarry << 7));
            break;

        case 4: // SLA: Shift Left Arithmetic
            newCarry = (val >> 7) & 0x01;
            res = static_cast<uint8_t>(val << 1);
            break;

        case 5: // SRA: Shift Right Arithmetic
            newCarry = val & 0x01;
            res = static_cast<uint8_t>((val >> 1) | (val & 0x80));
            break;

        case 6: // SWAP: Swap upper and lower nibbles
            newCarry = 0;
            res = static_cast<uint8_t>((val << 4) | (val >> 4));
            break;

        case 7: // SRL: Shift Right Logical
            newCarry = val & 0x01;
            res = static_cast<uint8_t>(val >> 1);
            break;

        default:
            throw std::runtime_error("Invalid instruction");
    }

    // Z = (res == 0), N = 0, H = 0, C = newCarry
    F = static_cast<uint8_t>((res == 0 ? 0x80 : 0x00) | (newCarry ? 0x10 : 0x00));
    return res;
}

uint16_t CPU::read_rp(const uint8_t index) const {
    switch (index & 0x03) {
        case 0: return getBC();
        case 1: return getDE();
        case 2: return getHL();
        case 3: return SP;
        default: throw std::runtime_error("Invalid instruction");
    }
}

void CPU::write_rp(const uint8_t index, const uint16_t val)     {
    switch (index & 0x03) {
        case 0:
            setBC(val);
            break;
        case 1:
            setDE(val);
            break;
        case 2:
            setHL(val);
            break;
        case 3:
            SP = val;
            break;
        default:
            throw std::runtime_error("Invalid instruction");
    }
}

uint16_t CPU::read_rp2(const uint8_t index) const {
    switch (index & 0x03) {
        case 0: return getBC();
        case 1: return getDE();
        case 2: return getHL();
        case 3: return getAF();
        default: throw std::runtime_error("Invalid register pair");
    }
}

void CPU::write_rp2(const uint8_t index, const uint16_t val) {
    switch (index & 0x03) {
        case 0:
            setBC(val);
            break;
        case 1:
            setDE(val);
            break;
        case 2:
            setHL(val);
            break;
        case 3:
            setAF(val);
            break;
        default:
            throw std::runtime_error("Invalid instruction");
    }
}

void CPU::push16(const uint16_t val) {
    SP -= 2;
    m_bus.write16(SP, val);
}

uint16_t CPU::pop16() {
    const uint16_t val = m_bus.read16(SP);
    SP += 2;
    return val;
}

bool CPU::check_cc(const uint8_t cc) const { //check condition codes for jump,call,return instructions
    switch (cc & 0x03) {
        case 0: return !getFlag(Flag::Z); // NZ
        case 1: return getFlag(Flag::Z);  // Z
        case 2: return !getFlag(Flag::C); // NC
        case 3: return getFlag(Flag::C);  // C
        default: throw std::runtime_error("Invalid condition code");
    }
}

void CPU::alu_op(const uint8_t op, const uint8_t val) {
    switch (op & 0x07) {
        case 0: { // ADD A, val
            const auto res = static_cast<uint16_t>(A) + val;
            const bool half = ((A & 0x0F) + (val & 0x0F)) > 0x0F;
            A = static_cast<uint8_t>(res);
            setFlag(Flag::Z, A == 0);
            setFlag(Flag::N, false);
            setFlag(Flag::H, half);
            setFlag(Flag::C, res > 0xFF);
            break;
        }
        case 1: { // ADC A, val
            const uint8_t carry = getFlag(Flag::C);
            const auto res = static_cast<uint16_t>(A) + val + carry;
            const bool half = ((A & 0x0F) + (val & 0x0F) + carry) > 0x0F;
            A = static_cast<uint8_t>(res);
            setFlag(Flag::Z, A == 0);
            setFlag(Flag::N, false);
            setFlag(Flag::H, half);
            setFlag(Flag::C, res > 0xFF);
            break;
        }
        case 2: { // SUB val
            const auto res = static_cast<uint8_t>(A - val);
            const bool half = (A & 0x0F) < (val & 0x0F);
            const bool carry = A < val;
            A = res;
            setFlag(Flag::Z, A == 0);
            setFlag(Flag::N, true);
            setFlag(Flag::H, half);
            setFlag(Flag::C, carry);
            break;
        }
        case 3: { // SBC A, val
            const uint8_t carryIn = getFlag(Flag::C);
            const auto res = static_cast<int>(A) - val - carryIn;
            const bool half = ((A & 0x0F) - (val & 0x0F) - carryIn) < 0;
            A = static_cast<uint8_t>(res);
            setFlag(Flag::Z, A == 0);
            setFlag(Flag::N, true);
            setFlag(Flag::H, half);
            setFlag(Flag::C, res < 0);
            break;
        }
        case 4: { // AND val
            A &= val;
            setFlag(Flag::Z, A == 0);
            setFlag(Flag::N, false);
            setFlag(Flag::H, true);  // Always sets H=1 on AND (Quirk)
            setFlag(Flag::C, false);
            break;
        }
        case 5: { // XOR val
            A ^= val;
            setFlag(Flag::Z, A == 0);
            setFlag(Flag::N, false);
            setFlag(Flag::H, false);
            setFlag(Flag::C, false);
            break;
        }
        case 6: { // OR val
            A |= val;
            setFlag(Flag::Z, A == 0);
            setFlag(Flag::N, false);
            setFlag(Flag::H, false);
            setFlag(Flag::C, false);
            break;
        }
        case 7: { // CP val (same flags as SUB, without modifying A)
            const auto res = static_cast<uint8_t>(A - val);
            setFlag(Flag::Z, res == 0);
            setFlag(Flag::N, true);
            setFlag(Flag::H, (A & 0x0F) < (val & 0x0F));
            setFlag(Flag::C, A < val);
            break;
        }
        default:
            throw std::runtime_error("Invalid condition code");
    }
}

uint8_t CPU::alu_inc8(const uint8_t val) {
    const auto res = static_cast<uint8_t>(val + 1);
    setFlag(Flag::Z, res == 0);
    setFlag(Flag::N, false);
    setFlag(Flag::H, (val & 0x0F) == 0x0F); // Overflow from bit 3 to bit 4
    // Flag::C is intentionally untouched
    return res;
}

uint8_t CPU::alu_dec8(const uint8_t val) {
    const auto res = static_cast<uint8_t>(val - 1);
    setFlag(Flag::Z, res == 0);
    setFlag(Flag::N, true);
    setFlag(Flag::H, (val & 0x0F) == 0x00); // Borrow from bit 4 to bit 3
    // Flag::C is intentionally untouched
    return res;
}

void CPU::alu_daa() {
    uint8_t adjust = 0;
    bool carry = getFlag(Flag::C);

    if (!getFlag(Flag::N)) {
        // After addition: adjust low/high nibbles if > 9 or Half-Carry/Carry occurred
        if (getFlag(Flag::H) || (A & 0x0F) > 0x09) {
            adjust |= 0x06;
        }
        if (carry || A > 0x99) {
            adjust |= 0x60;
            carry = true;
        }
        A = static_cast<uint8_t>(A + adjust);
    } else {
        // After subtraction: only adjust nibbles where Half-Carry or Carry occurred
        if (getFlag(Flag::H)) {
            adjust |= 0x06;
        }
        if (carry) {
            adjust |= 0x60;
        }
        A = static_cast<uint8_t>(A - adjust);
    }

    setFlag(Flag::Z, A == 0);
    setFlag(Flag::H, false); // DAA always clears H
    setFlag(Flag::C, carry);
}

void CPU::alu_add_hl(const uint16_t val) {
    const uint16_t hl = getHL();
    const uint32_t res = static_cast<uint32_t>(hl) + val;
    const bool half = ((hl & 0x0FFF) + (val & 0x0FFF)) > 0x0FFF;

    setHL(static_cast<uint16_t>(res));
    // Flag::Z is intentionally untouched
    setFlag(Flag::N, false);
    setFlag(Flag::H, half);
    setFlag(Flag::C, res > 0xFFFF);
}

uint16_t CPU::alu_add_sp_e8(const int8_t offset) {
    // H and C are computed using unsigned lower 8 bits of offset
    const auto uOffset = static_cast<uint8_t>(offset);
    const bool half = ((SP & 0x0F) + (uOffset & 0x0F)) > 0x0F;
    const bool carry = ((SP & 0xFF) + uOffset) > 0xFF;

    setFlag(Flag::Z, false);
    setFlag(Flag::N, false);
    setFlag(Flag::H, half);
    setFlag(Flag::C, carry);

    return static_cast<uint16_t>(SP + offset);
}
