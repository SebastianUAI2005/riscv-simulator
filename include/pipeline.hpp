#pragma once
#include "isa.hpp"
#include "decoder.hpp"
#include "alu.hpp"

// ============================================================
//  Registros de segmentación entre etapas del pipeline
//  IF/ID → ID/EX → EX/MEM → MEM/WB
// ============================================================

struct IF_ID {
    Word instr  = 0;
    Addr pc     = 0;
    bool valid  = false;
    bool stall  = false;
};

struct ID_EX {
    DecodedInstr decoded;
    Word   rs1_val = 0;
    Word   rs2_val = 0;
    Addr   pc      = 0;
    ALUOp  alu_op  = ALUOp::NOP;
    bool   valid   = false;
    bool   bubble  = false;     // hazard → instrucción nula
};

struct EX_MEM {
    DecodedInstr decoded;
    Word   alu_result = 0;
    Word   rs2_val    = 0;      // para stores
    Addr   pc         = 0;
    bool   zero       = false;  // flag ALU para branch
    bool   take_branch= false;
    Addr   branch_target = 0;
    bool   valid      = false;
    bool   bubble     = false;
};

struct MEM_WB {
    DecodedInstr decoded;
    Word   alu_result  = 0;
    Word   mem_data    = 0;     // dato leído de memoria
    Addr   pc          = 0;
    bool   mem_read    = false; // ¿hubo lectura de memoria?
    bool   valid       = false;
    bool   bubble      = false;
};

// ============================================================
//  Unidad de detección de hazards
// ============================================================
struct HazardResult {
    bool stall    = false;
    bool flush    = false;  // control hazard (branch taken)
};

class HazardUnit {
public:
    // Detecta load-use hazard (data hazard que requiere burbuja)
    static HazardResult detect(const ID_EX& id_ex, const IF_ID& if_id) {
        HazardResult r;
        if (!id_ex.valid || id_ex.bubble) return r;

        bool is_load = (id_ex.decoded.opcode == Opcode::LOAD);
        if (!is_load) return r;

        DecodedInstr next = Decoder::decode(if_id.instr);
        bool uses_rs1 = (id_ex.decoded.rd != 0) &&
                        (id_ex.decoded.rd == next.rs1);
        bool uses_rs2 = (id_ex.decoded.rd != 0) &&
                        (id_ex.decoded.rd == next.rs2) &&
                        (next.opcode != Opcode::IMM) &&
                        (next.opcode != Opcode::LOAD) &&
                        (next.opcode != Opcode::JALR);

        r.stall = uses_rs1 || uses_rs2;
        return r;
    }
};

// ============================================================
//  Unidad de forwarding
// ============================================================
enum class ForwardSrc { NONE, EX_MEM, MEM_WB };

struct ForwardResult {
    ForwardSrc src1 = ForwardSrc::NONE;
    ForwardSrc src2 = ForwardSrc::NONE;
};

class ForwardingUnit {
public:
    static ForwardResult compute(const ID_EX& id_ex,
                                  const EX_MEM& ex_mem,
                                  const MEM_WB& mem_wb) {
        ForwardResult f;

        uint8_t rs1 = id_ex.decoded.rs1;
        uint8_t rs2 = id_ex.decoded.rs2;

        // Forwarding desde EX/MEM
        if (ex_mem.valid && !ex_mem.bubble &&
            ex_mem.decoded.rd != 0) {
            bool writes_reg = writesRegister(ex_mem.decoded.opcode);
            if (writes_reg) {
                if (ex_mem.decoded.rd == rs1) f.src1 = ForwardSrc::EX_MEM;
                if (ex_mem.decoded.rd == rs2) f.src2 = ForwardSrc::EX_MEM;
            }
        }

        // Forwarding desde MEM/WB (prioridad menor)
        if (mem_wb.valid && !mem_wb.bubble &&
            mem_wb.decoded.rd != 0) {
            bool writes_reg = writesRegister(mem_wb.decoded.opcode);
            if (writes_reg) {
                if (mem_wb.decoded.rd == rs1 && f.src1 == ForwardSrc::NONE)
                    f.src1 = ForwardSrc::MEM_WB;
                if (mem_wb.decoded.rd == rs2 && f.src2 == ForwardSrc::NONE)
                    f.src2 = ForwardSrc::MEM_WB;
            }
        }

        return f;
    }

private:
    static bool writesRegister(Opcode op) {
        return op == Opcode::LUI   || op == Opcode::AUIPC ||
               op == Opcode::JAL   || op == Opcode::JALR  ||
               op == Opcode::LOAD  || op == Opcode::IMM   ||
               op == Opcode::REG;
    }
};
