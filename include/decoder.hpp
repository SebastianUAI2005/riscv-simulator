#pragma once
#include "isa.hpp"
#include <string>

// ============================================================
//  Decodificador RV32I
// ============================================================

class Decoder {
public:
    static DecodedInstr decode(Word raw) {
        DecodedInstr d;
        d.raw    = raw;
        d.opcode = getOpcode(raw);
        d.rd     = getRd(raw);
        d.rs1    = getRs1(raw);
        d.rs2    = getRs2(raw);
        d.funct3 = getFunct3(raw);
        d.funct7 = getFunct7(raw);
        d.valid  = true;

        switch (d.opcode) {
        case Opcode::LUI:
        case Opcode::AUIPC:
            d.imm = immU(raw);
            d.rs1 = d.rs2 = 0;
            d.mnemonic = (d.opcode == Opcode::LUI) ? "LUI" : "AUIPC";
            break;

        case Opcode::JAL:
            d.imm = immJ(raw);
            d.rs1 = d.rs2 = 0;
            d.mnemonic = "JAL";
            break;

        case Opcode::JALR:
            d.imm = immI(raw);
            d.rs2 = 0;
            d.mnemonic = "JALR";
            break;

        case Opcode::BRANCH:
            d.imm = immB(raw);
            d.rd  = 0;
            d.mnemonic = branchName(d.funct3);
            break;

        case Opcode::LOAD:
            d.imm = immI(raw);
            d.rs2 = 0;
            d.mnemonic = loadName(d.funct3);
            break;

        case Opcode::STORE:
            d.imm = immS(raw);
            d.rd  = 0;
            d.mnemonic = storeName(d.funct3);
            break;

        case Opcode::IMM:
            d.imm = immI(raw);
            d.rs2 = 0;
            // SLLI/SRLI/SRAI usan shamt en [24:20]
            if (d.funct3 == 0b001 || d.funct3 == 0b101)
                d.imm = (raw >> 20) & 0x1F;
            d.mnemonic = immAluName(d.funct3, d.funct7);
            break;

        case Opcode::REG:
            d.imm = 0;
            d.mnemonic = regAluName(d.funct3, d.funct7);
            break;

        case Opcode::ECALL:
            d.mnemonic = "ECALL";
            break;

        default:
            d.valid    = false;
            d.mnemonic = "UNKNOWN";
            break;
        }
        return d;
    }

private:
    static std::string branchName(uint8_t f3) {
        switch (f3) {
        case 0b000: return "BEQ";
        case 0b001: return "BNE";
        case 0b100: return "BLT";
        case 0b101: return "BGE";
        case 0b110: return "BLTU";
        case 0b111: return "BGEU";
        default:    return "B?";
        }
    }
    static std::string loadName(uint8_t f3) {
        switch (f3) {
        case 0b000: return "LB";
        case 0b001: return "LH";
        case 0b010: return "LW";
        case 0b100: return "LBU";
        case 0b101: return "LHU";
        default:    return "L?";
        }
    }
    static std::string storeName(uint8_t f3) {
        switch (f3) {
        case 0b000: return "SB";
        case 0b001: return "SH";
        case 0b010: return "SW";
        default:    return "S?";
        }
    }
    static std::string immAluName(uint8_t f3, uint8_t f7) {
        switch (f3) {
        case 0b000: return "ADDI";
        case 0b001: return "SLLI";
        case 0b010: return "SLTI";
        case 0b011: return "SLTIU";
        case 0b100: return "XORI";
        case 0b101: return (f7 == 0x20) ? "SRAI" : "SRLI";
        case 0b110: return "ORI";
        case 0b111: return "ANDI";
        default:    return "IMM?";
        }
    }
    static std::string regAluName(uint8_t f3, uint8_t f7) {
        switch (f3) {
        case 0b000: return (f7 == 0x20) ? "SUB" : "ADD";
        case 0b001: return "SLL";
        case 0b010: return "SLT";
        case 0b011: return "SLTU";
        case 0b100: return "XOR";
        case 0b101: return (f7 == 0x20) ? "SRA" : "SRL";
        case 0b110: return "OR";
        case 0b111: return "AND";
        default:    return "ALU?";
        }
    }
};
