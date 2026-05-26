#include <iostream>
#include <iomanip>
#include <vector>
#include <string>
#include <tuple>
#include "include/cpu.hpp"
#include "include/amdahl.hpp"
#include "include/benchmarks.hpp"

// ============================================================
//  Inicializa array en memoria para bubble sort
// ============================================================
void initSortArray(MainMemory& ram) {
    std::vector<int> arr = {64, 25, 12, 22, 11, 99, 3, 47};
    for (int i = 0; i < (int)arr.size(); i++)
        ram.writeWord(0x2000 + i * 4, (Word)arr[i]);
}

// Inicializa array para suma
void initSumArray(MainMemory& ram, int count) {
    for (int i = 0; i < count; i++)
        ram.writeWord(0x3000 + i * 4, (Word)(i + 1));
}

// ============================================================
//  Ejecuta un benchmark en Modo 1 y múltiples configs de Modo 2
// ============================================================
struct BenchResult {
    CPUStats simple_stats;
    CPUStats memory_stats;
    Word     result_val = 0;
};

using CacheConfig = std::tuple<uint32_t,uint32_t,uint32_t,std::string,ReplacePolicy>;

BenchResult runBenchmark(const std::string& name,
                          const std::vector<Word>& prog,
                          bool need_sort_array = false,
                          bool need_sum_array  = false,
                          int  sum_count       = 32) {
    std::cout << "\n╔══════════════════════════════════════════╗\n";
    std::cout << "║  Benchmark: " << std::left << std::setw(29) << name << "║\n";
    std::cout << "╚══════════════════════════════════════════╝\n";

    BenchResult res;

    // --- Modo 1: Pipeline simple ---
    {
        CPU cpu(RunMode::SIMPLE);
        cpu.loadInstructions(prog);
        if (need_sort_array) initSortArray(cpu.ram);
        if (need_sum_array)  initSumArray(cpu.ram, sum_count);
        cpu.run();
        res.simple_stats = cpu.stats;
        res.result_val   = cpu.getReg(rx10);
        std::cout << "\n[Modo 1 — Pipeline Simple]\n";
        cpu.printStats();
    }

    // --- Modo 2: distintas configuraciones de caché ---
    std::vector<CacheConfig> cfgs = {
        {1024, 16, 1, "Mapeo directo 1KB",  ReplacePolicy::LRU },
        {2048, 32, 2, "2-way LRU    2KB",   ReplacePolicy::LRU },
        {4096, 32, 4, "4-way LRU    4KB",   ReplacePolicy::LRU },
        {2048, 32, 2, "2-way FIFO   2KB",   ReplacePolicy::FIFO},
    };

    for (auto& [sz, blk, ways, label, rp] : cfgs) {
        CPU cpu(RunMode::MEMORY, 100);
        cpu.setupCache(sz, sz, blk, ways, rp, WritePolicy::WRITE_BACK, 2);
        cpu.loadInstructions(prog);
        if (need_sort_array) initSortArray(cpu.ram);
        if (need_sum_array)  initSumArray(cpu.ram, sum_count);
        cpu.run();

        std::cout << "\n[Modo 2 — " << label << "]\n";
        cpu.printStats();
        if (ways == 4 && rp == ReplacePolicy::LRU)
            res.memory_stats = cpu.stats;
    }
    return res;
}

// ============================================================
//  Verificar resultado del Bubble Sort
// ============================================================
void verifySortResult(CPU& cpu) {
    // Flush caché Write-Back antes de leer resultado desde RAM
    if (cpu.dcache) cpu.dcache->flushDirty();
    std::cout << "  Array resultado: ";
    bool sorted = true;
    Word prev = 0;
    for (int i = 0; i < 8; i++) {
        Word v = cpu.ram.readWord(0x2000 + i * 4);
        std::cout << v;
        if (i < 7) std::cout << ", ";
        if (v < prev) sorted = false;
        prev = v;
    }
    std::cout << (sorted ? "  [OK ordenado]" : "  [FAIL]") << "\n";
}

// ============================================================
//  Análisis Ley de Amdahl con datos reales del benchmark
// ============================================================
void amdahlAnalysis(const BenchResult& fib, const BenchResult& sum) {
    std::cout << "\n\n";
    std::cout << "╔══════════════════════════════════════════════════════════╗\n";
    std::cout << "║          LEY DE AMDAHL — ANÁLISIS CUANTITATIVO          ║\n";
    std::cout << "╚══════════════════════════════════════════════════════════╝\n";

    // --- Fibonacci ---
    {
        auto& s = fib.memory_stats;
        uint64_t total = s.cycles;
        if (total == 0) { std::cout << "(sin datos fibonacci)\n"; }
        else {
            double frac_mem  = std::min(0.40, (double)s.mem_cycles / total);
            double frac_ctrl = std::min(0.20, (double)s.flushes * 2.0 / total);
            double frac_exe  = std::max(0.10, 1.0 - frac_mem - frac_ctrl - 0.05);
            std::vector<AmdahlComponent> comps = {
                {"Ejecución ALU",      frac_exe,  2.0},
                {"Accesos a caché",    frac_mem,  4.0},
                {"Control (branches)", frac_ctrl, 1.5},
                {"VM / TLB",           0.05,      3.0},
            };
            AmdahlAnalyzer::analyze(comps, (double)total, "Fibonacci — Modo MEMORY");
        }
    }

    // --- Suma de array (intensivo en memoria) ---
    {
        auto& s = sum.memory_stats;
        uint64_t total = s.cycles;
        if (total > 0) {
            double frac_mem  = std::min(0.60, (double)s.mem_cycles / total);
            double frac_ctrl = std::min(0.10, (double)s.flushes * 2.0 / total);
            double frac_exe  = std::max(0.05, 1.0 - frac_mem - frac_ctrl - 0.05);
            std::vector<AmdahlComponent> comps = {
                {"Ejecución ALU",    frac_exe, 2.0},
                {"Accesos a caché", frac_mem,  8.0},  // caché más importante aquí
                {"Control",         frac_ctrl, 1.5},
                {"VM / TLB",        0.05,      3.0},
            };
            AmdahlAnalyzer::analyze(comps, (double)total, "Suma Array — Modo MEMORY");
        }
    }

    // --- Tabla speedup vs fracción mejorada ---
    std::cout << "\n";
    AmdahlAnalyzer::sweepFraction(4.0);

    // --- Comparativa modos ---
    std::cout << "\n╔══════════════════════════════════════════╗\n";
    std::cout << "║  Comparativa: Modo Simple vs Modo MEMORY ║\n";
    std::cout << "╚══════════════════════════════════════════╝\n";
    auto printCmp = [](const std::string& name, const BenchResult& r) {
        if (r.simple_stats.cycles == 0 || r.memory_stats.cycles == 0) return;
        double ov = (double)r.memory_stats.cycles / r.simple_stats.cycles;
        std::cout << std::left << std::setw(22) << name
                  << "  Simple: " << std::setw(8) << r.simple_stats.cycles
                  << " ciclos  CPI=" << std::fixed << std::setprecision(3)
                  << r.simple_stats.CPI()
                  << "  |  Memoria: " << std::setw(8) << r.memory_stats.cycles
                  << " ciclos  CPI=" << r.memory_stats.CPI()
                  << "  overhead=" << std::setprecision(2) << ov << "x\n";
    };
    printCmp("Fibonacci(10)",    fib);
    printCmp("Suma Array(32)",   sum);
}

// ============================================================
//  Main
// ============================================================
int main(int argc, char* argv[]) {
    bool trace = (argc > 1 && std::string(argv[1]) == "--trace");

    std::cout << "╔══════════════════════════════════════════════════════════╗\n";
    std::cout << "║   Simulador RISC-V RV32I — Pipeline 5 etapas            ║\n";
    std::cout << "║   Universidad Adolfo Ibáñez — Arq. Computadores 2026    ║\n";
    std::cout << "╚══════════════════════════════════════════════════════════╝\n";

    // Benchmark 1: Fibonacci
    auto fib = runBenchmark("Fibonacci(10)  esperado=55",
                             fibonacci_program(10));
    std::cout << "\n  >> Resultado fib(10) = " << fib.result_val
              << (fib.result_val == 55 ? "  [OK]" : "  [FAIL]") << "\n";

    // Verificación con trace si se pide
    if (trace) {
        CPU cpu_t(RunMode::SIMPLE);
        cpu_t.trace_enabled = true;
        cpu_t.loadInstructions(fibonacci_program(5));
        cpu_t.run();
        std::cout << "  [trace] fib(5)=" << cpu_t.getReg(rx10) << "\n";
    }

    // Benchmark 2: Suma de array (intensivo en memoria)
    auto sum = runBenchmark("Suma Array (32 enteros)",
                             array_sum_program(32, 0x3000),
                             false, true, 32);
    // La suma de 1+2+...+32 = 528
    std::cout << "\n  >> Resultado suma(1..32) = " << sum.result_val
              << (sum.result_val == 528 ? "  [OK]" : "  [FAIL]") << "\n";

    // Benchmark 3: Bubble Sort
    {
        std::cout << "\n╔══════════════════════════════════════════╗\n";
        std::cout << "║  Benchmark: Bubble Sort (8 elementos)    ║\n";
        std::cout << "╚══════════════════════════════════════════╝\n";

        CPU cpu(RunMode::SIMPLE);
        cpu.loadInstructions(bubble_sort_program(0x2000));
        initSortArray(cpu.ram);
        cpu.run();
        std::cout << "\n[Modo 1 — Pipeline Simple]\n";
        verifySortResult(cpu);
        cpu.printStats();

        CPU cpu2(RunMode::MEMORY, 100);
        cpu2.setupCache(2048, 2048, 32, 2, ReplacePolicy::LRU,
                        WritePolicy::WRITE_BACK, 2);
        cpu2.loadInstructions(bubble_sort_program(0x2000));
        initSortArray(cpu2.ram);
        cpu2.run();
        std::cout << "\n[Modo 2 — 2-way LRU 2KB]\n";
        verifySortResult(cpu2);
        cpu2.printStats();
    }

    // Análisis Amdahl
    amdahlAnalysis(fib, sum);

    std::cout << "\n[Simulación completa — todos los benchmarks ejecutados]\n";
    return 0;
}
