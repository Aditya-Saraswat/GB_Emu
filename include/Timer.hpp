#pragma once
#include <cstdint>

class Timer {
private:
    uint16_t m_divCounter{0xABCC};
    uint8_t m_tima{0x00};
    uint8_t m_tma{0x00};
    uint8_t m_tac{0xF8};

    [[nodiscard]] bool getTimerBit() const;
    void incrementTima(bool& irqRequested);

public:
    Timer() = default;
    ~Timer() = default;

    // Advances timer by tCycles; returns true if TIMA overflowed (requests Timer IRQ)
    bool tick(uint8_t tCycles);

    [[nodiscard]] uint8_t read(uint16_t addr) const;
    void write(uint16_t addr, uint8_t val, bool& irqRequested);
};
