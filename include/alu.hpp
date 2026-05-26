#pragma once
#include "isa.hpp"

// ============================================================
//  ALU RV32I
// ============================================================

enum class ALUOp {
    ADD, SUB, AND, OR, XOR,
    SLL, SRL, SRA,
    SLT, SLTU,
    PASS_B,   // para LUI (resultado = operando B)
    NOP
};

struct ALUResult {
    Word value = 0;
    bool zero  = false;   // para branch BEQ/BNE
};

class ALU {
public:
    static ALUResult execute(ALUOp op, Word a, Word b) {
        ALUResult r;
        switch (op) {
        case ALUOp::ADD:    r.value = a + b;                         break;
        case ALUOp::SUB:    r.value = a - b;                         break;
        case ALUOp::AND:    r.value = a & b;                         break;
        case ALUOp::OR:     r.value = a | b;                         break;
        case ALUOp::XOR:    r.value = a ^ b;                         break;
        case ALUOp::SLL:    r.value = a << (b & 0x1F);               break;
        case ALUOp::SRL:    r.value = a >> (b & 0x1F);               break;
        case ALUOp::SRA:    r.value = static_cast<Word>(
                                static_cast<SWord>(a) >> (b & 0x1F)); break;
        case ALUOp::SLT:    r.value = (static_cast<SWord>(a) <
                                       static_cast<SWord>(b)) ? 1 : 0; break;
        case ALUOp::SLTU:   r.value = (a < b) ? 1 : 0;              break;
        case ALUOp::PASS_B: r.value = b;                             break;
        default:            r.value = 0;                             break;
        }
        r.zero = (r.value == 0);
        return r;
    }

    // Determina ALUOp a partir de la instrucción decodificada
    static ALUOp selectOp(const DecodedInstr& d) {
        switch (d.opcode) {
        case Opcode::LUI:   return ALUOp::PASS_B;
        case Opcode::AUIPC: return ALUOp::ADD;
        case Opcode::JAL:
        case Opcode::JALR:  return ALUOp::ADD;   // calcula dirección
        case Opcode::LOAD:
        case Opcode::STORE: return ALUOp::ADD;   // dirección efectiva

        case Opcode::BRANCH:
            // BEQ/BNE usan SUB y miran zero; BLT etc. usan SLT
            switch (d.funct3) {
            case 0b000: case 0b001: return ALUOp::SUB;
            case 0b100: case 0b101: return ALUOp::SLT;
            case 0b110: case 0b111: return ALUOp::SLTU;
            default:                return ALUOp::SUB;
            }

        case Opcode::IMM:
            switch (d.funct3) {
            case 0b000: return ALUOp::ADD;
            case 0b001: return ALUOp::SLL;
            case 0b010: return ALUOp::SLT;
            case 0b011: return ALUOp::SLTU;
            case 0b100: return ALUOp::XOR;
            case 0b101: return (d.funct7 == 0x20) ? ALUOp::SRA : ALUOp::SRL;
            case 0b110: return ALUOp::OR;
            case 0b111: return ALUOp::AND;
            default:    return ALUOp::NOP;
            }

        case Opcode::REG:
            switch (d.funct3) {
            case 0b000: return (d.funct7 == 0x20) ? ALUOp::SUB : ALUOp::ADD;
            case 0b001: return ALUOp::SLL;
            case 0b010: return ALUOp::SLT;
            case 0b011: return ALUOp::SLTU;
            case 0b100: return ALUOp::XOR;
            case 0b101: return (d.funct7 == 0x20) ? ALUOp::SRA : ALUOp::SRL;
            case 0b110: return ALUOp::OR;
            case 0b111: return ALUOp::AND;
            default:    return ALUOp::NOP;
            }

        default: return ALUOp::NOP;
        }
    }
};
