#include "../include/Timer.hpp"

// This gets the bit on which falling edge detector rests on for tick (Tried to simulate the architecture in the Pan Docs)
bool Timer::getTimerBit() const {
    // Bit 2 of TAC enables the timer
    if ((m_tac & 0x04) == 0) {
        return false;
    }

    // Bits 1-0 select which bit of the 16-bit internal divider drives TIMA
    uint8_t bitPos = 9;
    switch (m_tac & 0x03) {
        case 0:  // 4096 Hz   (every 1024 T-cycles)
            bitPos = 9;
            break;
        case 1:  // 262144 Hz (every 16 T-cycles)
            bitPos = 3;
            break;
        case 2:  // 65536 Hz  (every 64 T-cycles)
            bitPos = 5;
            break;
        case 3:  // 16384 Hz  (every 256 T-cycles)
            bitPos = 7;
            break;
        default: break;
    }

    return ((m_divCounter >> bitPos) & 0x01) != 0;
}

void Timer::incrementTima(bool& irqRequested) {
    if (m_tima == 0xFF) {
        m_tima = m_tma;
        irqRequested = true;
    } else {
        ++m_tima;
    }
}

bool Timer::tick(const uint8_t tCycles) {
    bool irqRequested = false;

    for (uint8_t i = 0; i < tCycles; ++i) {
        const bool prevSignal = getTimerBit();
        ++m_divCounter;
        const bool currSignal = getTimerBit();

        // Falling edge (1 -> 0) on the selected AND-gate output increments TIMA
        if (prevSignal && !currSignal) {
            incrementTima(irqRequested);
        }
    }

    return irqRequested;
}

uint8_t Timer::read(const uint16_t addr) const {
    switch (addr) {
        case 0xFF04: return static_cast<uint8_t>(m_divCounter >> 8); // DIV
        case 0xFF05: return m_tima;                                  // TIMA
        case 0xFF06: return m_tma;                                   // TMA
        case 0xFF07: return static_cast<uint8_t>(m_tac | 0xF8);      // TAC (top 5 bits always 1)
        default:     return 0xFF;
    }
}

void Timer::write(const uint16_t addr, const uint8_t val, bool& irqRequested) {
    switch (addr) {
        case 0xFF04: { // Writing any value resets the entire 16-bit divider
            const bool prevSignal = getTimerBit();
            m_divCounter = 0x0000;
            // Resetting DIV while the selected bit was 1 causes a falling edge
            if (prevSignal && !getTimerBit()) {
                incrementTima(irqRequested);
            }
            break;
        }
        case 0xFF05: // TIMA
            m_tima = val;
            break;
        case 0xFF06: // TMA
            m_tma = val;
            break;
        case 0xFF07: { // TAC
            const bool prevSignal = getTimerBit();
            m_tac = static_cast<uint8_t>((val & 0x07) | 0xF8);
            // Changing clock select or disabling timer can also trigger a falling edge
            if (prevSignal && !getTimerBit()) {
                incrementTima(irqRequested);
            }
            break;
        }
        default:
            break;
    }
}
