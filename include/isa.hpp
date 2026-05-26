#pragma once
#include <cstdint>
#include <string>

// ============================================================
//  ISA RV32I — formatos de instrucción y opcodes
// ============================================================

using Word   = uint32_t;
using SWord  = int32_t;
using Addr   = uint32_t;

// --- Opcodes principales (bits [6:0]) -----------------------
enum class Opcode : uint8_t {
    LUI    = 0b0110111,
    AUIPC  = 0b0010111,
    JAL    = 0b1101111,
    JALR   = 0b1100111,
    BRANCH = 0b1100011,
    LOAD   = 0b0000011,
    STORE  = 0b0100011,
    IMM    = 0b0010011,  // operaciones inmediatas (ADDI, etc.)
    REG    = 0b0110011,  // operaciones registro-registro
    FENCE  = 0b0001111,
    ECALL  = 0b1110011,
    UNKNOWN= 0xFF,
};

// --- Funct3 para BRANCH ------------------------------------
enum class BranchFunct3 : uint8_t {
    BEQ  = 0b000,
    BNE  = 0b001,
    BLT  = 0b100,
    BGE  = 0b101,
    BLTU = 0b110,
    BGEU = 0b111,
};

// --- Funct3 para LOAD --------------------------------------
enum class LoadFunct3 : uint8_t {
    LB  = 0b000,
    LH  = 0b001,
    LW  = 0b010,
    LBU = 0b100,
    LHU = 0b101,
};

// --- Funct3 para STORE -------------------------------------
enum class StoreFunct3 : uint8_t {
    SB = 0b000,
    SH = 0b001,
    SW = 0b010,
};

// --- Funct3/7 para ALU IMM/REG ----------------------------
enum class AluFunct3 : uint8_t {
    ADD_SUB = 0b000,
    SLL     = 0b001,
    SLT     = 0b010,
    SLTU    = 0b011,
    XOR     = 0b100,
    SRL_SRA = 0b101,
    OR      = 0b110,
    AND     = 0b111,
};

// --- Instrucción decodificada ------------------------------
struct DecodedInstr {
    Word    raw       = 0;
    Opcode  opcode    = Opcode::UNKNOWN;
    uint8_t rd        = 0;
    uint8_t rs1       = 0;
    uint8_t rs2       = 0;
    uint8_t funct3    = 0;
    uint8_t funct7    = 0;
    SWord   imm       = 0;       // inmediato con extensión de signo
    bool    valid     = false;
    std::string mnemonic;        // para traza/debug
};

// --- Extracción de campos ----------------------------------
inline Opcode   getOpcode(Word w) { return static_cast<Opcode>(w & 0x7F); }
inline uint8_t  getRd    (Word w) { return (w >> 7)  & 0x1F; }
inline uint8_t  getFunct3(Word w) { return (w >> 12) & 0x07; }
inline uint8_t  getRs1   (Word w) { return (w >> 15) & 0x1F; }
inline uint8_t  getRs2   (Word w) { return (w >> 20) & 0x1F; }
inline uint8_t  getFunct7(Word w) { return (w >> 25) & 0x7F; }

// Extensión de signo genérica
inline SWord signExtend(uint32_t val, int bits) {
    uint32_t mask = 1u << (bits - 1);
    return static_cast<SWord>((val ^ mask) - mask);
}

// Inmediatos por formato
inline SWord immI(Word w) { return signExtend(w >> 20, 12); }
inline SWord immS(Word w) {
    uint32_t v = ((w >> 25) << 5) | ((w >> 7) & 0x1F);
    return signExtend(v, 12);
}
inline SWord immB(Word w) {
    uint32_t v = ((w >> 31) << 12) | (((w >> 7) & 1) << 11) |
                 (((w >> 25) & 0x3F) << 5) | (((w >> 8) & 0xF) << 1);
    return signExtend(v, 13);
}
inline SWord immU(Word w) { return static_cast<SWord>(w & 0xFFFFF000); }
inline SWord immJ(Word w) {
    uint32_t v = ((w >> 31) << 20)   | (((w >> 12) & 0xFF) << 12) |
                 (((w >> 20) & 1) << 11) | (((w >> 21) & 0x3FF) << 1);
    return signExtend(v, 21);
}
