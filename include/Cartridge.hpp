#pragma once
#include <vector>

class Cartridge
{
private:
    bool isLoaded{false};
    bool ramEnabled{false};
    uint8_t romBank{1};
    uint8_t ramBank{0};
    uint8_t bankingMode{0};
    int cartridgeType{0};
    size_t romSize{0};
    size_t ramSize{0};
    std::vector<uint8_t> romBuffer;
    std::vector<uint8_t> ramBuffer;
public:
    Cartridge();
    ~Cartridge();
    void load(const std::string& cartridgePath);
    [[nodiscard]] uint8_t readROM(uint16_t addr) const;
    [[nodiscard]] uint8_t readRAM(uint16_t addr) const;
    void writeROM(uint16_t addr ,uint8_t val);
    void writeRAM(uint16_t addr ,uint8_t val);
};