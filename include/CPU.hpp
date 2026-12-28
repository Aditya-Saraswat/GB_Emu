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

    bool halted = false;
    bool IME = false;
    bool imeScheduled = false;

    struct OpCodeEntry {
        const char* disassembly;
        uint8_t ticks;
        void (CPU::*execute)();
    };

    static const std::array<OpCodeEntry, 256> baseTable;
    static const std::array<OpCodeEntry, 256> cb_baseTable;

public:
    explicit CPU(Bus& bus);
    ~CPU();

    uint8_t handleInterrupts();
    void haltBugHandler();
    uint8_t fetch8();
    uint16_t fetch16();
    uint8_t step();

    [[nodiscard]] uint16_t getAF() const;
    void setAF(uint16_t val);
    [[nodiscard]] uint16_t getBC() const;
    void setBC(uint16_t val);
    [[nodiscard]] uint16_t getDE() const;
    void setDE(uint16_t val);
    [[nodiscard]] uint16_t getHL() const;
    void setHL(uint16_t val);
};