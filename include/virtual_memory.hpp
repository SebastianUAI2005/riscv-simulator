#pragma once
#include <unordered_map>
#include <deque>
#include <stdexcept>
#include <cstdint>
#include "isa.hpp"

// ============================================================
//  Memoria virtual — tabla de páginas de 2 niveles + TLB
//
//  Espacio virtual 32-bit:
//    bits [31:22] → índice tabla nivel 1  (VPN1, 10 bits)
//    bits [21:12] → índice tabla nivel 2  (VPN2, 10 bits)
//    bits [11: 0] → offset de página      (4 KB)
// ============================================================

static constexpr uint32_t PAGE_BITS   = 12;
static constexpr uint32_t PAGE_SIZE   = 1u << PAGE_BITS;   // 4 KB
static constexpr uint32_t VPN1_SHIFT  = 22;
static constexpr uint32_t VPN2_SHIFT  = 12;
static constexpr uint32_t VPN_MASK    = 0x3FF;              // 10 bits

struct TLBStats {
    uint64_t accesses  = 0;
    uint64_t hits      = 0;
    uint64_t misses    = 0;
    uint64_t page_faults = 0;
    double   hit_rate() const {
        return accesses ? 100.0 * hits / accesses : 0.0;
    }
};

class VirtualMemory {
public:
    static constexpr uint32_t TLB_SIZE      = 64;   // entradas TLB
    static constexpr uint32_t PFN_BASE      = 0;    // frame físico inicial
    TLBStats stats;

    VirtualMemory() : next_pfn_(1) {}  // frame 0 reservado para null

    // Traduce dirección virtual → física.
    // Lanza page_fault_exception si no hay mapeo (simula page fault).
    Addr translate(Addr vaddr) {
        uint32_t vpn1   = (vaddr >> VPN1_SHIFT) & VPN_MASK;
        uint32_t vpn2   = (vaddr >> VPN2_SHIFT) & VPN_MASK;
        uint32_t offset = vaddr & (PAGE_SIZE - 1);
        uint32_t vpn    = (vpn1 << 10) | vpn2;  // VPN completo para TLB

        stats.accesses++;

        // Buscar en TLB
        auto it = tlb_.find(vpn);
        if (it != tlb_.end()) {
            stats.hits++;
            return (it->second << PAGE_BITS) | offset;
        }

        stats.misses++;

        // Buscar en tabla de páginas de 2 niveles
        auto d1 = page_dir_.find(vpn1);
        if (d1 != page_dir_.end()) {
            auto& pt = d1->second;
            auto d2 = pt.find(vpn2);
            if (d2 != pt.end()) {
                uint32_t pfn = d2->second;
                insertTLB(vpn, pfn);
                return (pfn << PAGE_BITS) | offset;
            }
        }

        // Page fault: asignar nueva página física
        stats.page_faults++;
        uint32_t pfn = allocatePage(vpn1, vpn2);
        insertTLB(vpn, pfn);
        return (pfn << PAGE_BITS) | offset;
    }

    // Mapea explícitamente un rango virtual → físico (e.g., al cargar programa)
    void mapRange(Addr vbase, Addr pbase, uint32_t size) {
        uint32_t pages = (size + PAGE_SIZE - 1) / PAGE_SIZE;
        for (uint32_t i = 0; i < pages; i++) {
            Addr vaddr = vbase + i * PAGE_SIZE;
            uint32_t pfn = (pbase + i * PAGE_SIZE) >> PAGE_BITS;
            uint32_t vpn1 = (vaddr >> VPN1_SHIFT) & VPN_MASK;
            uint32_t vpn2 = (vaddr >> VPN2_SHIFT) & VPN_MASK;
            uint32_t vpn  = (vpn1 << 10) | vpn2;
            page_dir_[vpn1][vpn2] = pfn;
            tlb_[vpn] = pfn;  // pre-llenar TLB
        }
    }

    void flushTLB() { tlb_.clear(); tlb_order_.clear(); }

    std::string statsString() const {
        return "TLB: accesos=" + std::to_string(stats.accesses) +
               " hits=" + std::to_string(stats.hits) +
               " misses=" + std::to_string(stats.misses) +
               " page_faults=" + std::to_string(stats.page_faults) +
               " hit_rate=" + std::to_string(stats.hit_rate()) + "%";
    }

private:
    // TLB: vpn → pfn (LRU con deque)
    std::unordered_map<uint32_t, uint32_t> tlb_;
    std::deque<uint32_t>                    tlb_order_;

    // Tabla de páginas 2 niveles: vpn1 → (vpn2 → pfn)
    std::unordered_map<uint32_t,
        std::unordered_map<uint32_t, uint32_t>> page_dir_;

    uint32_t next_pfn_;

    uint32_t allocatePage(uint32_t vpn1, uint32_t vpn2) {
        uint32_t pfn = next_pfn_++;
        page_dir_[vpn1][vpn2] = pfn;
        return pfn;
    }

    void insertTLB(uint32_t vpn, uint32_t pfn) {
        if (tlb_.size() >= TLB_SIZE) {
            // Evictar entrada más antigua (FIFO)
            uint32_t old = tlb_order_.front();
            tlb_order_.pop_front();
            tlb_.erase(old);
        }
        tlb_[vpn] = pfn;
        tlb_order_.push_back(vpn);
    }
};
