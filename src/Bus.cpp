#include "../include/Bus.hpp"
#include "../include/Cartridge.hpp"
#include <iostream>


Bus::Bus(Cartridge& cart) : m_cartridge(cart) {}
Bus::~Bus() = default;

void Bus::tick(const uint8_t tCycles) {
    // tick tCycles times and set interrupt at timer bit(if any)
    if (m_timer.tick(tCycles)) io[0x0F] |= 0x04; //timer bit = 2nd
}

uint8_t Bus::read(const uint16_t addr) const {
    if(addr<0x8000){
        return m_cartridge.readROM(addr);
    }
    else if (addr<0xA000) { //VRAM
        return vram[addr-0x8000];
    }
    else if (addr<0xC000) { //8KB RAM region
        return m_cartridge.readRAM(addr);
    }
    else if (addr<0xE000) { //WRAM
        return wram[addr-0xC000];
    }
    else if (addr<0xFE00) { //WRAM echo
        return wram[addr - 0xE000];
    }
    else if (addr<0xFEA0) { //OAM
        return oam[addr - 0xFE00];
    }
    else if (addr<0xFF00) { //Forbidden
        return 0xFF;
    }
    else if (addr<0xFF80) { //IO-registers
        if (addr==0xFF01 || addr==0xFF02 || addr==0xFF0F) {
            return io[addr-0xFF00];
        }
        else if (addr>=0xFF04 && addr<=0xFF07) {
            return m_timer.read(addr);
        }
        else if (addr == 0xFF44) {
            return 0x90; // Temporary VBlank stub for Blargg test ROMs
        }
        else {
            return 0xFF;
        }
    }
    else if (addr<0xFFFF) { //HRAM
        return hram[addr - 0xFF80];
    }
    else {
        return IE;
    }

}

uint16_t Bus::read16(const uint16_t addr) const {
    const uint16_t lo = read(addr);
    const uint16_t hi = read(addr + 1);
    return static_cast<uint16_t>((hi << 8) | lo);
}

void Bus::write(const uint16_t addr, const uint8_t val) {
    if(addr<0x8000){
        m_cartridge.writeROM(addr,val);
    }
    else if (addr<0xA000) {
        vram[addr-0x8000] = val;
    }
    else if (addr<0xC000) {
        m_cartridge.writeRAM(addr,val);
    }
    else if (addr<0xE000) {
        wram[addr-0xC000] = val;
    }
    else if (addr<0xFE00) {
        wram[addr - 0xE000] = val;
    }
    else if (addr<0xFEA0) {
        oam[addr - 0xFE00] = val;
    }
    else if (addr<0xFF00) {}
    else if (addr<0xFF80) {
        if (addr==0xFF01 || addr==0xFF0F) {
            io[addr-0xFF00] = val;
        }
        else if (addr==0xFF02) {
            if (val != 0x81) io[addr-0xFF00] = val;
            else {
                std::cout<<static_cast<char>(io[0x01])<<std::flush;
                io[addr-0xFF00] = val & 0x7f;
            }
        }
        else if (addr>=0xFF04 && addr<=0xFF07) {
            // writing checks irq because writing can increment TIMA which can inturn overflow and cause an interrupt
            bool irq = false;
            m_timer.write(addr, val, irq);
            if (irq) {
                io[0x0F] |= 0x04; // Set Bit 2 (Timer) in IF
            }
        }
    }
    else if (addr<0xFFFF) {
        hram[addr - 0xFF80] = val;
    }
    else {
        IE = val;
    }
}

void Bus::write16(const uint16_t addr, const uint16_t val) {
    const uint8_t lo = val & 0x00FF;
    const uint8_t hi = (val >> 8) & 0x00FF;
    write(addr, lo);
    write(addr + 1, hi);
}

