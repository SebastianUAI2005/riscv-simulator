#include <cassert>
#include <iostream>
#include <vector>
#include "../include/cpu.hpp"
#include "../include/amdahl.hpp"
#include "../include/benchmarks.hpp"

static int tests_passed = 0;
static int tests_failed = 0;

#define TEST(name, expr) do { \
    if (expr) { std::cout << "  [OK]  " << name << "\n"; tests_passed++; } \
    else       { std::cout << "  [FAIL] " << name << "\n"; tests_failed++; } \
} while(0)

// Helpers locales para tests (sin conflicto con benchmarks.hpp)
static constexpr Word T_ADDI(int rd,int rs1,int imm){ return mk_ADDI(rd,rs1,imm); }
static constexpr Word T_ADD (int rd,int rs1,int rs2){ return mk_ADD(rd,rs1,rs2);  }
static constexpr Word T_SUB (int rd,int rs1,int rs2){ return mk_SUB(rd,rs1,rs2);  }
static constexpr Word T_LW  (int rd,int rs1,int imm){ return mk_LW(rd,rs1,imm);   }
static constexpr Word T_SW  (int rs2,int rs1,int imm){ return mk_SW(rs2,rs1,imm); }

void test_alu() {
    std::cout << "\n--- Test ALU ---\n";
    TEST("ADD 3+5=8",    ALU::execute(ALUOp::ADD,  3,  5).value == 8);
    TEST("SUB 10-3=7",   ALU::execute(ALUOp::SUB, 10,  3).value == 7);
    TEST("AND 0xF&0x5",  ALU::execute(ALUOp::AND, 0xF, 0x5).value == 0x5);
    TEST("OR  0xF|0x5",  ALU::execute(ALUOp::OR,  0xF, 0x5).value == 0xF);
    TEST("XOR 0xF^0xF",  ALU::execute(ALUOp::XOR, 0xF, 0xF).value == 0);
    TEST("SLL 1<<3=8",   ALU::execute(ALUOp::SLL,  1,  3).value == 8);
    TEST("SRL 8>>1=4",   ALU::execute(ALUOp::SRL,  8,  1).value == 4);
    TEST("SRA -8>>1=-4", ALU::execute(ALUOp::SRA,  (Word)(-8), 1).value == (Word)(-4));
    TEST("SLT -1<0",     ALU::execute(ALUOp::SLT,  (Word)-1, 0).value == 1);
    TEST("SLTU 0<MAX",   ALU::execute(ALUOp::SLTU, 0, (Word)-1).value == 1);
    TEST("ZERO flag",    ALU::execute(ALUOp::SUB, 5, 5).zero == true);
}

void test_decoder() {
    std::cout << "\n--- Test Decodificador ---\n";
    Word addi = mk_ADDI(1, 0, 42);
    auto d = Decoder::decode(addi);
    TEST("ADDI opcode",   d.opcode == Opcode::IMM);
    TEST("ADDI rd=1",     d.rd == 1);
    TEST("ADDI rs1=0",    d.rs1 == 0);
    TEST("ADDI imm=42",   d.imm == 42);
    TEST("ADDI mnemonic", d.mnemonic == "ADDI");

    Word add = mk_ADD(3, 1, 2);
    auto d2 = Decoder::decode(add);
    TEST("ADD opcode",  d2.opcode == Opcode::REG);
    TEST("ADD rd=3",    d2.rd == 3);
    TEST("ADD rs1=1",   d2.rs1 == 1);
    TEST("ADD rs2=2",   d2.rs2 == 2);

    auto d3 = Decoder::decode(ECALL_INSTR);
    TEST("ECALL opcode", d3.opcode == Opcode::ECALL);
}

void test_cache() {
    std::cout << "\n--- Test Caché L1 ---\n";
    MainMemory ram(100);
    ram.writeWord(0x100, 0xDEADBEEF);
    CacheL1 cache(1024, 16, 2, ReplacePolicy::LRU, WritePolicy::WRITE_BACK, 2, ram);

    uint32_t val = 0;
    cache.readWord(0x100, val);
    TEST("Cache miss count=1", cache.stats.misses() == 1);
    TEST("Cache hit count=0",  cache.stats.read_hits == 0);
    TEST("Cache read value",   val == 0xDEADBEEF);

    cache.readWord(0x100, val);
    TEST("Cache hit count=1",  cache.stats.read_hits == 1);
    TEST("Hit rate > 0",       cache.stats.hit_rate() > 0.0);

    cache.writeWord(0x100, 0x12345678);
    cache.readWord(0x100, val);
    TEST("Cache write+read",   val == 0x12345678);
}

void test_vmem() {
    std::cout << "\n--- Test Memoria Virtual ---\n";
    VirtualMemory vm;
    vm.mapRange(0x1000, 0x1000, 0x4000);
    TEST("Traducción base",    vm.translate(0x1000) == 0x1000);
    TEST("Traducción +offset", vm.translate(0x1004) == 0x1004);
    vm.translate(0x1000);
    TEST("TLB hit",            vm.stats.hits >= 1);
    uint64_t faults_before = vm.stats.page_faults;
    vm.translate(0x9000);
    TEST("Page fault",         vm.stats.page_faults == faults_before + 1);
}

void test_cpu_simple() {
    std::cout << "\n--- Test CPU Simple ---\n";
    CPU cpu(RunMode::SIMPLE);
    cpu.loadInstructions({ mk_ADDI(rx10, rx0, 99), ECALL_INSTR });
    cpu.run();
    TEST("ADDI x10=99",  cpu.getReg(rx10) == 99);
    TEST("CPU halted",   cpu.halted());
    TEST("Ciclos > 0",   cpu.stats.cycles > 0);
}

void test_fibonacci() {
    std::cout << "\n--- Test Fibonacci ---\n";
    CPU cpu(RunMode::SIMPLE);
    cpu.loadInstructions(fibonacci_program(10));
    cpu.run();
    TEST("fib(10)=55",  cpu.getReg(rx10) == 55);

    CPU cpu2(RunMode::SIMPLE);
    cpu2.loadInstructions(fibonacci_program(0));
    cpu2.run();
    TEST("fib(0)=0",    cpu2.getReg(rx10) == 0);

    CPU cpu3(RunMode::SIMPLE);
    cpu3.loadInstructions(fibonacci_program(1));
    cpu3.run();
    TEST("fib(1)=1",    cpu3.getReg(rx10) == 1);

    CPU cpu4(RunMode::SIMPLE);
    cpu4.loadInstructions(fibonacci_program(7));
    cpu4.run();
    TEST("fib(7)=13",   cpu4.getReg(rx10) == 13);
}

void test_forwarding() {
    std::cout << "\n--- Test Forwarding ---\n";
    CPU cpu(RunMode::SIMPLE);
    cpu.loadInstructions({
        mk_ADDI(rx1, rx0, 10),
        mk_ADDI(rx2, rx0, 20),
        mk_ADD(rx3, rx1, rx2),    // forwarding desde EX/MEM
        mk_ADD(rx4, rx3, rx1),    // forwarding encadenado
        ECALL_INSTR
    });
    cpu.run();
    TEST("Forwarding x3=30", cpu.getReg(rx3) == 30);
    TEST("Forwarding x4=40", cpu.getReg(rx4) == 40);
    TEST("Forwards > 0",     cpu.stats.forwards > 0);
}

void test_load_store() {
    std::cout << "\n--- Test Load/Store + Hazard ---\n";
    CPU cpu(RunMode::SIMPLE);
    cpu.setReg(rx2, 0x8000);  // sp
    cpu.loadInstructions({
        mk_ADDI(rx1, rx0, 0x55),
        mk_SW(rx1, rx2, 0),
        mk_LW(rx5, rx2, 0),
        mk_ADD(rx6, rx5, rx1),
        ECALL_INSTR
    });
    cpu.run();
    TEST("SW+LW x5=0x55",     cpu.getReg(rx5) == 0x55);
    TEST("ADD resultado=0xAA", cpu.getReg(rx6) == 0xAA);
    TEST("Stalls detectados",  cpu.stats.stalls > 0);
}

void test_cpu_memory_mode() {
    std::cout << "\n--- Test CPU Modo MEMORY ---\n";
    CPU cpu(RunMode::MEMORY, 50);
    cpu.setupCache(2048, 2048, 16, 2, ReplacePolicy::LRU, WritePolicy::WRITE_BACK, 2);
    cpu.loadInstructions(fibonacci_program(8));
    cpu.run();
    TEST("fib(8)=21 con caché+VM", cpu.getReg(rx10) == 21);
}

void test_amdahl() {
    std::cout << "\n--- Test Ley de Amdahl ---\n";
    double s = AmdahlAnalyzer::speedup(0.9, 10.0);
    TEST("Amdahl 90%/10x ≈ 5.26", s > 5.2 && s < 5.3);
    double lim = AmdahlAnalyzer::maxSpeedup(0.75);
    TEST("Límite 75% = 4x",        lim > 3.99 && lim < 4.01);
    double s2 = AmdahlAnalyzer::speedup(0.5, 2.0);
    TEST("50%/2x ≈ 1.33",          s2 > 1.32 && s2 < 1.34);
}

int main() {
    std::cout << "========================================\n";
    std::cout << "  Suite de Tests — Simulador RISC-V\n";
    std::cout << "========================================\n";

    test_alu();
    test_decoder();
    test_cache();
    test_vmem();
    test_cpu_simple();
    test_fibonacci();
    test_forwarding();
    test_load_store();
    test_cpu_memory_mode();
    test_amdahl();

    std::cout << "\n========================================\n";
    std::cout << "  Resultado: " << tests_passed << " pasados, "
              << tests_failed << " fallados\n";
    std::cout << "========================================\n";
    return tests_failed == 0 ? 0 : 1;
}
