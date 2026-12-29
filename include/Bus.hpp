#pragma once
#include <array>
#include "Timer.hpp"

class Cartridge;
class Timer;

class Bus
{
private:
    Cartridge& m_cartridge;
    Timer m_timer;
    std::array<uint8_t, 0x2000> vram{};
    std::array<uint8_t, 0x2000> wram{};
    std::array<uint8_t, 0x00A0> oam{};
    std::array<uint8_t, 0x0080> io{};
    std::array<uint8_t, 0x007F> hram{};
    uint8_t IE{};

public:
    explicit Bus(Cartridge& cart);
    ~Bus();
    [[nodiscard]] uint8_t read(uint16_t addr) const;
    [[nodiscard]] uint16_t read16(uint16_t addr) const;
    void write(uint16_t addr, uint8_t val);
    void write16(uint16_t addr, uint16_t val);

    void tick(uint8_t tCycles);
};