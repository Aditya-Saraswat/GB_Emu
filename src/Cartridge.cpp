#include "../include/Cartridge.hpp"
#include <string>
#include <fstream>
#include <stdexcept>
#include <iostream>
#include <string_view>

Cartridge::Cartridge() = default;

Cartridge::~Cartridge() = default;

void Cartridge::load(const std::string& cartridgePath){

    //opening the file into buffer
    if(isLoaded) throw std::runtime_error("Multiple loads on cartridge");

    std::ifstream file(cartridgePath, std::ios::binary | std::ios::ate);
    if (!file) throw std::runtime_error("Cartridge cannot open");

    const std::streamsize size = file.tellg();

    if (size < 0) throw std::runtime_error("Failed to determine cartridge size");
    if (size<0x150) throw std::runtime_error("Corrupted cartridge");

    file.seekg(0, std::ios::beg);

    romBuffer.resize(static_cast<size_t>(size));
    if(!file.read(reinterpret_cast<char*>(romBuffer.data()),size)){
        throw std::runtime_error("Failed to read cartridge");
    }

    //Setting Cart type,ramEnabled, ROM and RAM size
    cartridgeType = romBuffer[0x0147];
    if (cartridgeType==0x08 || cartridgeType==0x09) ramEnabled = true;

    //checking is enough buffer is allocated
    if (romBuffer[0x0148] <= 0x08) {
        romSize = size_t{0x8000} << romBuffer[0x0148];
    } else {
        throw std::runtime_error("Corrupted cartridge");
    }

    if (romBuffer.size() < romSize) {
        throw std::runtime_error("Corrupted cartridge");
    }

    switch (romBuffer[0x0149])
    {
    case 0x00:
        ramSize = 0;
        break;
    
    case 0x01:
        ramSize = 0x0800;
        break;

    case 0x02:
        ramSize = 0x2000;
        break;

    case 0x03:
        ramSize = 0x8000;
        break;

    case 0x04:
        ramSize = 0x20000;
        break;

    case 0x05:
        ramSize = 0x10000;
        break;
    
    default:
        throw std::runtime_error("Corrupted cartridge");
    }
    ramBuffer.resize(ramSize);

    isLoaded = true;


    //Logging Title,RAM and ROM size
    std::size_t len = 0;
    while (len<16 && std::isprint(static_cast<unsigned char>(romBuffer[len+0x0134]))) {len++;}
    std::string_view sv(reinterpret_cast<const char*>(romBuffer.data()+0x0134), len);
    std::cout<<"Title: "<<sv<<'\n';
    std::cout<<"RAM: "<<ramSize<<'\n';
    std::cout<<"ROM: "<<romSize<<'\n';
}

uint8_t Cartridge::readROM(const uint16_t addr) const{
    if (!isLoaded) return 0xFF;

    switch (cartridgeType) {
        case 0x00: case 0x08: case 0x09: //ROM ONLY
            if (addr>=romBuffer.size()) return 0xFF;
            return romBuffer[addr];

        case 0x01: case 0x02: case 0x03: //MBC 1
            if (addr<0x4000) {
                if (bankingMode == 0) return romBuffer[addr];

                auto bank = static_cast<size_t>(ramBank << 5);
                bank %= (romSize / 0x4000);
                return romBuffer[(bank * 0x4000) + addr];
            }
            else if (addr<0x8000) {
                auto bank = static_cast<size_t>((ramBank << 5) | romBank);
                bank %= (romSize / 0x4000);
                return romBuffer[(bank * 0x4000) + (addr - 0x4000)];
            }

            else return 0xFF;

        case 0x0F: case 0x10: case 0x11: case 0x12: case 0x13: //MBC 3
            if (addr<0x4000) return romBuffer[addr];

            else if (addr<0x8000) {
                const size_t bank = romBank % (romSize / 0x4000);
                return romBuffer[(bank * 0x4000) + (addr - 0x4000)];
            }

            else return 0xFF;

        default:
            return 0xFF;
    }
}

void Cartridge::writeROM(const uint16_t addr ,const uint8_t val){
    if (!isLoaded) return;

    switch (cartridgeType) {
        case 0x00: case 0x08: case 0x09:  //ROM ONLY
            return;

        case 0x01: case 0x02: case 0x03: //MBC 1
            if (addr<0x2000) {
                ramEnabled = ((val & 0x0F) == 0x0A); //unlocking RAM to save state
            }

            else if (addr<0x4000) {
                romBank = val&0x1F ? val&0x1F : 1; //MBC 1 quirk
            }

            else if (addr < 0x6000) {
                ramBank = val & 0x03; // RAM Bank Number / Upper 2 bits of ROM Bank Number
            }

            else if (addr < 0x8000) {
                bankingMode = val & 0x01; // Banking Mode Select (0 = Simple ROM mode, 1 = Advanced RAM/ROM mode)
            }
            return;

        case 0x0F: case 0x10: case 0x11: case 0x12: case 0x13: //MBC 3
            if (addr<0x2000) {
                ramEnabled = ((val & 0x0F) == 0x0A);
            }

            else if (addr<0x4000) {
                romBank = val&0x7F ? val&0x7F : 1;
            }

            else if (addr < 0x6000) {
                ramBank = val;
            }

            else if (addr < 0x8000) {
                return;
            }

            return;

        default:
            return;
    }
}

uint8_t Cartridge::readRAM(const uint16_t addr) const{
    if (!isLoaded || !ramEnabled || ramBuffer.empty()) return 0xFF;

    uint8_t effectiveRamBank;

    switch (cartridgeType) {
        case 0x00: case 0x08: case 0x09:  //ROM ONLY
            effectiveRamBank = 0;
            break;

        case 0x01: case 0x02: case 0x03: //MBC 1
            effectiveRamBank = bankingMode ? (ramBank&0x03) : 0;
            break;

        case 0x0F: case 0x10: case 0x11: case 0x12: case 0x13: //MBC 3
            if (ramBank>=0x08 && ramBank<=0x0C) {
                return 0xFF; //placeholder for clock register
            }
            effectiveRamBank = ramBank & 0x03;
            break;

        default:
            return 0xFF;
    }

    if (size_t index = (effectiveRamBank * 0x2000) + (addr - 0xA000); index<ramBuffer.size()) {
        return ramBuffer[index];
    }
    else return 0xFF;

}

void Cartridge::writeRAM(const uint16_t addr ,const uint8_t val){
    if (!isLoaded || !ramEnabled || ramBuffer.empty()) return;

    uint8_t effectiveRamBank;

    switch (cartridgeType) {
        case 0x00: case 0x08: case 0x09:  //ROM ONLY
            effectiveRamBank = 0;
            break;

        case 0x01: case 0x02: case 0x03: //MBC 1
            effectiveRamBank = bankingMode ? (ramBank&0x03) : 0;
            break;

        case 0x0F: case 0x10: case 0x11: case 0x12: case 0x13: //MBC 3
            if (ramBank>=0x08 && ramBank<=0x0C) {
                return; //placeholder for clock register
            }
            effectiveRamBank = ramBank & 0x03;
            break;

        default:
            return;
    }

    if (size_t index = (effectiveRamBank * 0x2000) + (addr - 0xA000); index<ramBuffer.size()) {
        ramBuffer[index] = val;
    }
    else return;
}