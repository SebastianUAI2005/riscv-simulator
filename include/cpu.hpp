#pragma once
#include <array>
#include <stdexcept>
#include <iostream>
#include <iomanip>
#include <string>
#include "isa.hpp"
#include "decoder.hpp"
#include "alu.hpp"
#include "pipeline.hpp"
#include "memory.hpp"
#include "virtual_memory.hpp"

// ============================================================
//  Estadísticas del procesador
// ============================================================
struct CPUStats {
    uint64_t cycles         = 0;
    uint64_t instructions   = 0;
    uint64_t stalls         = 0;
    uint64_t flushes        = 0;
    uint64_t forwards       = 0;
    uint64_t branches       = 0;
    uint64_t branches_taken = 0;
    uint64_t mem_cycles     = 0;

    double CPI() const { return instructions ? (double)cycles / instructions : 0.0; }
    double IPC() const { return cycles ? (double)instructions / cycles : 0.0; }
};

enum class RunMode { SIMPLE, MEMORY };

// ============================================================
//  CPU RISC-V RV32I — Pipeline 5 etapas
// ============================================================
class CPU {
public:
    static constexpr uint32_t NUM_REGS   = 32;
    static constexpr uint32_t PC_RESET   = 0x1000;
    static constexpr uint64_t MAX_CYCLES = 10'000'000;

    RunMode       mode;
    CPUStats      stats;
    bool          trace_enabled = false;
    MainMemory    ram;
    CacheL1*      icache = nullptr;
    CacheL1*      dcache = nullptr;
    VirtualMemory vmem;

    CPU(RunMode m = RunMode::SIMPLE, uint32_t mem_latency = 100)
        : mode(m), ram(mem_latency) {
        regs_.fill(0);
        pc_ = PC_RESET;
    }
    ~CPU() { delete icache; delete dcache; }

    void setupCache(uint32_t isize, uint32_t dsize,
                    uint32_t block, uint32_t ways,
                    ReplacePolicy rp, WritePolicy wp,
                    uint32_t hit_lat = 2) {
        delete icache; delete dcache;
        icache = new CacheL1(isize, block, ways, rp, wp, hit_lat, ram);
        dcache = new CacheL1(dsize, block, ways, rp, wp, hit_lat, ram);
    }

    void loadProgram(const std::vector<uint8_t>& prog, Addr base = PC_RESET) {
        ram.loadProgram(base, prog);
        if (mode == RunMode::MEMORY) {
            // Mapear código
            vmem.mapRange(base, base, prog.size() + 0x1000);
            // Mapear regiones de datos usadas por benchmarks
            vmem.mapRange(0x2000, 0x2000, 0x1000);  // bubble sort array
            vmem.mapRange(0x3000, 0x3000, 0x1000);  // array sum
            vmem.mapRange(0x8000, 0x8000, 0x1000);  // stack
        }
        pc_ = base;
    }

    void loadInstructions(const std::vector<Word>& instrs, Addr base = PC_RESET) {
        std::vector<uint8_t> bytes;
        for (Word w : instrs) {
            bytes.push_back( w        & 0xFF);
            bytes.push_back((w >>  8) & 0xFF);
            bytes.push_back((w >> 16) & 0xFF);
            bytes.push_back((w >> 24) & 0xFF);
        }
        loadProgram(bytes, base);
    }

    void run() {
        halted_ = false;
        uint64_t guard = 0;
        while (!halted_ && guard++ < MAX_CYCLES)
            tick();
    }

    // --------------------------------------------------------
    //  tick() — un ciclo de reloj completo
    //
    //  Diseño snapshot-based:
    //    1. Captura estado de todos los registros de pipeline
    //    2. EX decide si hay salto/branch (modifica pc_)
    //    3. Si hubo salto → ID e IF insertan burbujas
    //       Si no hubo   → ID e IF avanzan normalmente
    //
    //  Esto garantiza que el flush del JAL/branch afecta
    //  a ID e IF del MISMO ciclo, evitando la race condition.
    // --------------------------------------------------------
    void tick() {
        stats.cycles++;

        // Snapshots al inicio del ciclo (estado de todos los registros)
        const IF_ID   s_if  = if_id_;
        const ID_EX   s_id  = id_ex_;
        const EX_MEM  s_ex  = ex_mem_;
        const MEM_WB  s_mem = mem_wb_;

        // WB y MEM siempre corren independientemente
        do_WB(s_mem);
        do_MEM(s_ex);

        // EX corre y devuelve si hubo un salto
        bool jumped = false;
        do_EX(s_id, s_ex, s_mem, jumped);

        if (jumped) {
            // Vaciar IF/ID: las instrucciones en vuelo son inválidas
            if_id_ = {};
            id_ex_ = {};
        } else {
            // Pipeline normal: detectar hazards, avanzar ID e IF
            HazardResult hz = HazardUnit::detect(s_id, s_if);
            if (hz.stall) {
                // Load-use hazard: insertar burbuja en ID/EX, congelar IF/ID
                id_ex_       = {};
                id_ex_.bubble = true;
                // if_id_ no cambia (congelado), pc_ ya no se incrementó
                stats.stalls++;
            } else {
                do_ID(s_if);
                do_IF();
            }
        }

        if (trace_enabled) printTrace();
    }

    Word getReg(int r)      const { return regs_[r & 0x1F]; }
    void setReg(int r, Word v)    { if (r) regs_[r & 0x1F] = v; }
    Addr getPC()            const { return pc_; }
    bool halted()           const { return halted_; }

    void printStats() const {
        std::cout << "\n=== Estadísticas CPU ===\n"
                  << "Ciclos:        " << stats.cycles        << "\n"
                  << "Instrucciones: " << stats.instructions  << "\n"
                  << "CPI:           " << std::fixed << std::setprecision(3)
                  << stats.CPI() << "\n"
                  << "IPC:           " << stats.IPC()         << "\n"
                  << "Stalls:        " << stats.stalls        << "\n"
                  << "Flushes:       " << stats.flushes       << "\n"
                  << "Forwards:      " << stats.forwards      << "\n"
                  << "Branches:      " << stats.branches
                  << " (tomados: " << stats.branches_taken << ")\n";
        if (mode == RunMode::MEMORY) {
            if (icache) printCacheStats("I-Cache", *icache);
            if (dcache) printCacheStats("D-Cache", *dcache);
            std::cout << vmem.statsString() << "\n";
        }
    }

private:
    std::array<Word, NUM_REGS> regs_;
    Addr   pc_;
    bool   halted_ = false;

    IF_ID   if_id_;
    ID_EX   id_ex_;
    EX_MEM  ex_mem_;
    MEM_WB  mem_wb_;

    // --------------------------------------------------------
    //  WB — Write Back
    // --------------------------------------------------------
    void do_WB(const MEM_WB& s) {
        if (!s.valid || s.bubble) return;
        const auto& d = s.decoded;
        stats.instructions++;

        if (d.opcode == Opcode::ECALL) { halted_ = true; return; }

        uint8_t rd = d.rd;
        if (rd == 0) return;

        Word result = 0; bool write = false;
        switch (d.opcode) {
        case Opcode::LUI: case Opcode::AUIPC:
        case Opcode::IMM: case Opcode::REG:
            result = s.alu_result; write = true; break;
        case Opcode::LOAD:
            result = s.mem_data;   write = true; break;
        case Opcode::JAL: case Opcode::JALR:
            result = s.pc + 4;     write = true; break;
        default: break;
        }
        if (write) regs_[rd] = result;
    }

    // --------------------------------------------------------
    //  MEM — Memory Access
    // --------------------------------------------------------
    void do_MEM(const EX_MEM& s) {
        if (!s.valid || s.bubble) {
            mem_wb_ = {}; mem_wb_.bubble = true; return;
        }

        const auto& d = s.decoded;
        Addr  eff = s.alu_result;
        Word  data = 0;
        bool  did_read = false;
        uint32_t extra = 0;

        if (d.opcode == Opcode::LOAD) {
            did_read = true;
            if (mode == RunMode::MEMORY && dcache) {
                Addr pa = vmem.translate(eff);
                extra = dcache->readWord(pa, data);
            } else {
                data = ram.readWord(eff);
            }
            data = signExtendLoad(data, d.funct3);
        }
        if (d.opcode == Opcode::STORE) {
            Word val = s.rs2_val;
            if (mode == RunMode::MEMORY && dcache) {
                Addr pa = vmem.translate(eff);
                extra = dcache->writeWord(pa, val);
            } else {
                storeValue(eff, val, d.funct3);
            }
        }

        stats.mem_cycles += extra;
        if (extra > 2) stats.cycles += extra - 2;

        mem_wb_.decoded    = d;
        mem_wb_.alu_result = s.alu_result;
        mem_wb_.mem_data   = data;
        mem_wb_.pc         = s.pc;
        mem_wb_.mem_read   = did_read;
        mem_wb_.valid      = true;
        mem_wb_.bubble     = false;
    }

    // --------------------------------------------------------
    //  EX — Execute
    //  jumped=true si se detectó JAL/JALR/branch tomado
    // --------------------------------------------------------
    void do_EX(const ID_EX& s, const EX_MEM& s_ex, const MEM_WB& s_mem,
               bool& jumped) {
        jumped = false;
        if (!s.valid || s.bubble) {
            ex_mem_ = {}; ex_mem_.bubble = true; return;
        }

        const auto& d = s.decoded;

        // --- Forwarding ------------------------------------------
        ForwardResult fw = ForwardingUnit::compute(s, s_ex, s_mem);
        Word a = s.rs1_val, b = s.rs2_val;

        if (fw.src1 == ForwardSrc::EX_MEM) {
            a = s_ex.alu_result; stats.forwards++;
        } else if (fw.src1 == ForwardSrc::MEM_WB) {
            a = s_mem.mem_read ? s_mem.mem_data : s_mem.alu_result;
            stats.forwards++;
        }
        if (fw.src2 == ForwardSrc::EX_MEM) {
            b = s_ex.alu_result; stats.forwards++;
        } else if (fw.src2 == ForwardSrc::MEM_WB) {
            b = s_mem.mem_read ? s_mem.mem_data : s_mem.alu_result;
            stats.forwards++;
        }

        // --- Selección operandos ALU -----------------------------
        Word alu_a = (d.opcode == Opcode::AUIPC) ? s.pc : a;
        Word alu_b = b;
        if (d.opcode == Opcode::IMM  || d.opcode == Opcode::LOAD  ||
            d.opcode == Opcode::STORE || d.opcode == Opcode::JALR  ||
            d.opcode == Opcode::LUI   || d.opcode == Opcode::AUIPC)
            alu_b = static_cast<Word>(d.imm);

        ALUResult ar = ALU::execute(s.alu_op, alu_a, alu_b);

        // --- Resolución de saltos --------------------------------
        bool take = false; Addr target = 0;

        if (d.opcode == Opcode::BRANCH) {
            stats.branches++;
            take = evalBranch(d.funct3, a, b, ar);
            if (take) {
                target = s.pc + static_cast<Word>(d.imm);
                stats.branches_taken++;
                pc_ = target;
                stats.flushes++;
                jumped = true;
            }
        } else if (d.opcode == Opcode::JAL) {
            target = s.pc + static_cast<Word>(d.imm);
            pc_ = target;
            stats.flushes++;
            jumped = true;
        } else if (d.opcode == Opcode::JALR) {
            target = (a + static_cast<Word>(d.imm)) & ~1u;
            pc_ = target;
            stats.flushes++;
            jumped = true;
        }

        ex_mem_.decoded       = d;
        ex_mem_.alu_result    = ar.value;
        ex_mem_.rs2_val       = b;
        ex_mem_.pc            = s.pc;
        ex_mem_.zero          = ar.zero;
        ex_mem_.take_branch   = take;
        ex_mem_.branch_target = target;
        ex_mem_.valid         = true;
        ex_mem_.bubble        = false;
    }

    // --------------------------------------------------------
    //  ID — Instruction Decode + Register Read
    // --------------------------------------------------------
    void do_ID(const IF_ID& s_if) {
        if (!s_if.valid) { id_ex_ = {}; return; }

        DecodedInstr d  = Decoder::decode(s_if.instr);
        id_ex_.decoded  = d;
        id_ex_.rs1_val  = regs_[d.rs1];
        id_ex_.rs2_val  = regs_[d.rs2];
        id_ex_.pc       = s_if.pc;
        id_ex_.alu_op   = ALU::selectOp(d);
        id_ex_.valid    = true;
        id_ex_.bubble   = false;
    }

    // --------------------------------------------------------
    //  IF — Instruction Fetch
    // --------------------------------------------------------
    void do_IF() {
        if (halted_) return;
        Word raw = fetchInstruction(pc_);
        if_id_.instr = raw;
        if_id_.pc    = pc_;
        if_id_.valid = true;
        pc_ += 4;
    }

    // --------------------------------------------------------
    //  Helpers
    // --------------------------------------------------------
    Word fetchInstruction(Addr addr) {
        if (mode == RunMode::MEMORY && icache) {
            Addr pa = vmem.translate(addr);
            Word w = 0; icache->readWord(pa, w); return w;
        }
        return ram.readWord(addr);
    }

    bool evalBranch(uint8_t f3, Word a, Word b, ALUResult ar) const {
        switch (f3) {
        case 0b000: return  ar.zero;
        case 0b001: return !ar.zero;
        case 0b100: return static_cast<SWord>(a) <  static_cast<SWord>(b);
        case 0b101: return static_cast<SWord>(a) >= static_cast<SWord>(b);
        case 0b110: return a <  b;
        case 0b111: return a >= b;
        default:    return false;
        }
    }

    Word signExtendLoad(Word data, uint8_t f3) const {
        switch (f3) {
        case 0b000: return static_cast<Word>(signExtend(data & 0xFF,   8));
        case 0b001: return static_cast<Word>(signExtend(data & 0xFFFF, 16));
        case 0b010: return data;
        case 0b100: return data & 0xFF;
        case 0b101: return data & 0xFFFF;
        default:    return data;
        }
    }

    void storeValue(Addr addr, Word val, uint8_t f3) {
        switch (f3) {
        case 0b000: ram.writeByte(addr, val & 0xFF);   break;
        case 0b001: ram.writeHalf(addr, val & 0xFFFF); break;
        case 0b010: ram.writeWord(addr, val);           break;
        }
    }

    void printTrace() const {
        if (mem_wb_.valid && !mem_wb_.bubble)
            std::cout << "[WB] PC=0x" << std::hex << std::setw(8) << std::setfill('0')
                      << mem_wb_.pc << "  " << std::left << std::setw(8)
                      << mem_wb_.decoded.mnemonic
                      << "  rd=x" << std::dec << (int)mem_wb_.decoded.rd << "\n";
    }

    static void printCacheStats(const std::string& name, const CacheL1& c) {
        std::cout << "\n--- " << name << " ---\n"
                  << c.configString() << "\n"
                  << "Accesos: " << c.stats.accesses()
                  << "  Hits: "  << c.stats.hits()
                  << "  Misses: "<< c.stats.misses()
                  << "  Hit rate: " << std::fixed << std::setprecision(2)
                  << c.stats.hit_rate() << "%\n"
                  << "Evictions: " << c.stats.evictions << "\n";
    }
};
