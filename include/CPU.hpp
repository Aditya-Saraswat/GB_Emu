#pragma once
#include <array>
#include <cstdint>

class Bus;

class CPU
{
private:
    Bus& m_bus;
    uint8_t A{0x01};
    uint8_t F{0xB0};
    uint8_t B{0x00};
    uint8_t C{0x13};
    uint8_t D{0x00};
    uint8_t E{0xD8};
    uint8_t H{0x01};
    uint8_t L{0x4D};

    uint16_t SP{0xFFFE};
    uint16_t PC{0x0100};

    uint8_t m_IE{0};
    uint8_t m_IF{0};
    uint8_t pending{0};
    bool haltBug{false};
    uint8_t currentOpcode{0};

    uint8_t cycles{0};

    bool halted = false;
    bool IME = false;
    bool imeScheduled = false;

    enum class Flag : uint8_t {
        Z = 1 << 7,
        N = 1 << 6,
        H = 1 << 5,
        C = 1 << 4
    };

public:
    explicit CPU(Bus& bus);
    ~CPU();

    uint8_t handleInterrupts();
    void haltBugHandler();
    uint8_t fetch8();
    uint16_t fetch16();
    uint8_t step();

    uint8_t execute(uint8_t opcode);
    uint8_t executeCB(uint8_t opcode);

    [[nodiscard]] uint16_t getAF() const;
    void setAF(uint16_t val);
    [[nodiscard]] uint16_t getBC() const;
    void setBC(uint16_t val);
    [[nodiscard]] uint16_t getDE() const;
    void setDE(uint16_t val);
    [[nodiscard]] uint16_t getHL() const;
    void setHL(uint16_t val);

    [[nodiscard]] bool getFlag(Flag f) const {return (F & static_cast<uint8_t>(f)) != 0;}
    void setFlag(Flag f, const bool val) {if (val) F |= static_cast<uint8_t>(f); else F &= ~static_cast<uint8_t>(f);}

    [[nodiscard]] uint8_t read_r(uint8_t index) const;
    void write_r(uint8_t index, uint8_t value);

    void alu_bit(uint8_t bit, uint8_t val);
    uint8_t exec_rot_shift(uint8_t op, uint8_t val);

    [[nodiscard]] uint16_t read_rp(uint8_t index) const;
    void write_rp(uint8_t index, uint16_t val);

    [[nodiscard]] uint16_t read_rp2(uint8_t index) const;
    void write_rp2(uint8_t index, uint16_t val);

    void push16(uint16_t val);
    uint16_t pop16();
    [[nodiscard]] bool check_cc(uint8_t cc) const;

    void alu_op(uint8_t op, uint8_t val);
    uint8_t alu_inc8(uint8_t val);
    uint8_t alu_dec8(uint8_t val);
    void alu_daa();
    void alu_add_hl(uint16_t val);
    uint16_t alu_add_sp_e8(int8_t offset);

};