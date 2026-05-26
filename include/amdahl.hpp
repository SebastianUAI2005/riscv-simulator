#pragma once
#include <vector>
#include <string>
#include <iostream>
#include <iomanip>
#include <cmath>

// ============================================================
//  Ley de Amdahl — análisis cuantitativo de speedup
// ============================================================

struct AmdahlComponent {
    std::string name;
    double fraction;    // fracción del tiempo total (0..1)
    double speedup;     // mejora aplicada a ese componente
};

class AmdahlAnalyzer {
public:
    // Speedup teórico: S = 1 / ((1-p) + p/s)
    static double speedup(double fraction_improved, double local_speedup) {
        if (local_speedup <= 0) return 0.0;
        return 1.0 / ((1.0 - fraction_improved) + fraction_improved / local_speedup);
    }

    // Límite teórico cuando local_speedup → ∞
    static double maxSpeedup(double fraction_improved) {
        return 1.0 / (1.0 - fraction_improved);
    }

    // Análisis multi-componente
    static void analyze(const std::vector<AmdahlComponent>& comps,
                        double baseline_cycles,
                        const std::string& title = "Análisis Amdahl") {
        std::cout << "\n====== " << title << " ======\n";
        std::cout << std::left << std::setw(22) << "Componente"
                  << std::right << std::setw(10) << "Fracción"
                  << std::setw(12) << "Speedup_local"
                  << std::setw(14) << "Speedup_global"
                  << std::setw(14) << "Límite_teórico"
                  << "\n";
        std::cout << std::string(72, '-') << "\n";

        for (auto& c : comps) {
            double sg  = speedup(c.fraction, c.speedup);
            double lim = maxSpeedup(c.fraction);
            std::cout << std::left  << std::setw(22) << c.name
                      << std::right << std::setw(10) << std::fixed << std::setprecision(3) << c.fraction
                      << std::setw(12) << c.speedup
                      << std::setw(14) << sg
                      << std::setw(14) << lim
                      << "\n";
        }

        // Caso combinado (mejoras independientes aplicadas simultáneamente)
        double denom = 0.0;
        for (auto& c : comps) denom += c.fraction / c.speedup;
        double remaining = 1.0;
        for (auto& c : comps) remaining -= c.fraction;
        double combined = 1.0 / (remaining + denom);

        std::cout << std::string(72, '-') << "\n";
        std::cout << "Speedup combinado (todas las mejoras): "
                  << std::fixed << std::setprecision(4) << combined << "x\n";
        std::cout << "Ciclos estimados post-mejora: "
                  << (uint64_t)(baseline_cycles / combined) << "\n";
    }

    // Genera tabla de speedup vs fracción mejorada (para gráfico)
    static void sweepFraction(double local_speedup, int steps = 10) {
        std::cout << "\n--- Speedup global vs fracción mejorada (speedup_local="
                  << local_speedup << ") ---\n";
        std::cout << std::setw(12) << "Fracción" << std::setw(16) << "Speedup_global\n";
        for (int i = 1; i <= steps; i++) {
            double p  = (double)i / steps;
            double sg = speedup(p, local_speedup);
            std::cout << std::setw(12) << std::fixed << std::setprecision(2) << p
                      << std::setw(16) << sg << "\n";
        }
    }
};
