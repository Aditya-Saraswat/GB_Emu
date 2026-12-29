#include "../include/Cartridge.hpp"
#include "../include/Bus.hpp"
#include "../include/CPU.hpp"

#include <cstdint>
#include <cstdlib>
#include <exception>
#include <iostream>
#include <string>

int main(int argc, char* argv[]) {
    if (argc < 2) {
        std::cerr << "Usage: " << argv[0] << " <path_to_rom.gb> [max_t_cycles]\n";
        return 1;
    }

    const std::string romPath = argv[1];

    // Default cap: ~300M T-cycles (~71 simulated seconds, enough for full cpu_instrs.gb)
    uint64_t maxCycles = 300'000'000ULL;
    if (argc >= 3) {
        maxCycles = std::strtoull(argv[2], nullptr, 10);
    }

    Cartridge cartridge;
    try {
        cartridge.load(romPath);
    } catch (const std::exception& e) {
        std::cerr << "\nFailed to load ROM: " << e.what() << '\n';
        return 1;
    }

    Bus bus(cartridge);
    CPU cpu(bus);

    uint64_t totalCycles = 0;

    try {
        uint8_t cycles;
        while (totalCycles < maxCycles) {
            cycles = cpu.step();
            bus.tick(cycles);
            totalCycles += cycles;
        }
    } catch (const std::exception& e) {
        std::cerr << "\n[CPU Exception at " << totalCycles << " T-cycles]: " << e.what() << '\n';
        return 1;
    }

    std::cout << "\n[Finished " << totalCycles << " T-cycles]\n";
    return 0;
}
