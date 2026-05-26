#pragma once
#include <vector>
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <string>
#include <deque>
#include "isa.hpp"

// ============================================================
//  Memoria principal (RAM simulada)
// ============================================================
class MainMemory {
public:
    static constexpr uint32_t SIZE = 1 << 20;  // 1 MB
    uint32_t latency_cycles;                    // latencia configurable

    explicit MainMemory(uint32_t latency = 100)
        : latency_cycles(latency), data_(SIZE, 0) {}

    uint8_t  readByte (Addr a) const { checkBounds(a,1); return data_[a]; }
    uint16_t readHalf (Addr a) const { checkBounds(a,2); uint16_t v; memcpy(&v,&data_[a],2); return v; }
    uint32_t readWord (Addr a) const { checkBounds(a,4); uint32_t v; memcpy(&v,&data_[a],4); return v; }

    void writeByte(Addr a, uint8_t  v){ checkBounds(a,1); data_[a]=v; }
    void writeHalf(Addr a, uint16_t v){ checkBounds(a,2); memcpy(&data_[a],&v,2); }
    void writeWord(Addr a, uint32_t v){ checkBounds(a,4); memcpy(&data_[a],&v,4); }

    // Carga un bloque de bytes (para inicializar programa)
    void loadProgram(Addr base, const std::vector<uint8_t>& prog) {
        checkBounds(base, prog.size());
        memcpy(&data_[base], prog.data(), prog.size());
    }

private:
    std::vector<uint8_t> data_;
    void checkBounds(Addr a, size_t n) const {
        if (a + n > SIZE)
            throw std::out_of_range("MainMemory: acceso fuera de rango en 0x" +
                                    std::to_string(a));
    }
};

// ============================================================
//  Política de reemplazo
// ============================================================
enum class ReplacePolicy { LRU, FIFO };
enum class WritePolicy   { WRITE_BACK, WRITE_THROUGH };

// ============================================================
//  Caché L1 configurable
//   - Tamaño, asociatividad, bloque, política reemplazo/escritura
// ============================================================
struct CacheStats {
    uint64_t reads      = 0;
    uint64_t writes     = 0;
    uint64_t read_hits  = 0;
    uint64_t write_hits = 0;
    uint64_t evictions  = 0;
    uint64_t total_cycles = 0;

    uint64_t accesses()    const { return reads + writes; }
    uint64_t hits()        const { return read_hits + write_hits; }
    uint64_t misses()      const { return accesses() - hits(); }
    double   hit_rate()    const {
        return accesses() ? 100.0 * hits() / accesses() : 0.0;
    }
};

class CacheL1 {
public:
    // Parámetros configurables
    uint32_t      cache_size;    // bytes totales
    uint32_t      block_size;    // bytes por bloque (línea)
    uint32_t      assoc;         // vías (1 = directo, N = N-way)
    ReplacePolicy rp;
    WritePolicy   wp;
    uint32_t      hit_cycles;    // latencia en hit (ciclos)
    MainMemory&   mem;
    CacheStats    stats;

    CacheL1(uint32_t size, uint32_t block, uint32_t ways,
            ReplacePolicy rpl, WritePolicy wpl,
            uint32_t hit_lat, MainMemory& m)
        : cache_size(size), block_size(block), assoc(ways),
          rp(rpl), wp(wpl), hit_cycles(hit_lat), mem(m)
    {
        num_sets_ = cache_size / (block_size * assoc);
        sets_.resize(num_sets_);
        for (auto& s : sets_) {
            s.lines.resize(assoc);
            s.order.clear();
        }
        offset_bits_ = __builtin_ctz(block_size);   // log2(block_size)
        index_bits_  = __builtin_ctz(num_sets_);     // log2(num_sets)
        tag_shift_   = offset_bits_ + index_bits_;
    }

    // Lee una word (4 bytes). Retorna ciclos consumidos.
    uint32_t readWord(Addr addr, uint32_t& out_val) {
        stats.reads++;
        auto [tag, idx, off] = decompose(addr);
        int way = findLine(idx, tag);

        if (way >= 0) {
            stats.read_hits++;
            out_val = extractWord(sets_[idx].lines[way].data, off);
            updateLRU(idx, way);
            stats.total_cycles += hit_cycles;
            return hit_cycles;
        }
        // Miss: traer bloque de memoria
        uint32_t cycles = mem.latency_cycles;
        int victim = evict(idx);
        writeback(idx, victim);
        fetchBlock(addr, idx, tag, victim);
        out_val = extractWord(sets_[idx].lines[victim].data, off);
        stats.total_cycles += cycles + hit_cycles;
        return cycles + hit_cycles;
    }

    // Escribe una word. Retorna ciclos consumidos.
    uint32_t writeWord(Addr addr, uint32_t val) {
        stats.writes++;
        auto [tag, idx, off] = decompose(addr);
        int way = findLine(idx, tag);

        if (way >= 0) {
            stats.write_hits++;
            insertWord(sets_[idx].lines[way].data, off, val);
            sets_[idx].lines[way].dirty = true;
            updateLRU(idx, way);
            if (wp == WritePolicy::WRITE_THROUGH) {
                mem.writeWord(blockBase(addr), val);  // simplificado
            }
            stats.total_cycles += hit_cycles;
            return hit_cycles;
        }
        // Write-miss
        uint32_t cycles = mem.latency_cycles;
        int victim = evict(idx);
        writeback(idx, victim);
        fetchBlock(addr, idx, tag, victim);
        insertWord(sets_[idx].lines[victim].data, off, val);
        sets_[idx].lines[victim].dirty = true;
        if (wp == WritePolicy::WRITE_THROUGH) {
            mem.writeWord(addr, val);
        }
        stats.total_cycles += cycles + hit_cycles;
        return cycles + hit_cycles;
    }

    // Escribe todas las líneas dirty a RAM (flush completo para Write-Back)
    void flushDirty() {
        for (uint32_t idx = 0; idx < num_sets_; idx++) {
            for (int w = 0; w < (int)assoc; w++) {
                auto& line = sets_[idx].lines[w];
                if (line.valid && line.dirty) {
                    Addr base = (line.tag << tag_shift_) | (idx << offset_bits_);
                    for (uint32_t i = 0; i < block_size; i++)
                        mem.writeByte(base + i, line.data[i]);
                    line.dirty = false;
                }
            }
        }
    }

    std::string configString() const {
        return "Cache L1: " + std::to_string(cache_size/1024) + "KB, " +
               std::to_string(assoc) + "-way, bloque=" +
               std::to_string(block_size) + "B, sets=" +
               std::to_string(num_sets_) + ", " +
               (rp == ReplacePolicy::LRU ? "LRU" : "FIFO") + ", " +
               (wp == WritePolicy::WRITE_BACK ? "Write-Back" : "Write-Through");
    }

private:
    struct CacheLine {
        uint32_t              tag   = 0;
        bool                  valid = false;
        bool                  dirty = false;
        std::vector<uint8_t>  data;
    };
    struct CacheSet {
        std::vector<CacheLine> lines;
        std::deque<int>        order;  // para LRU/FIFO
    };

    std::vector<CacheSet> sets_;
    uint32_t num_sets_, offset_bits_, index_bits_, tag_shift_;

    struct AddrParts { uint32_t tag, idx, off; };
    AddrParts decompose(Addr a) const {
        uint32_t off = a & (block_size - 1);
        uint32_t idx = (a >> offset_bits_) & (num_sets_ - 1);
        uint32_t tag = a >> tag_shift_;
        return {tag, idx, off};
    }
    Addr blockBase(Addr a) const { return a & ~(block_size - 1); }

    int findLine(uint32_t idx, uint32_t tag) const {
        for (int w = 0; w < (int)assoc; w++)
            if (sets_[idx].lines[w].valid && sets_[idx].lines[w].tag == tag)
                return w;
        return -1;
    }

    int evict(uint32_t idx) {
        // Busca línea inválida primero
        for (int w = 0; w < (int)assoc; w++)
            if (!sets_[idx].lines[w].valid) return w;
        // Reemplazo
        int victim = sets_[idx].order.front();
        sets_[idx].order.pop_front();
        stats.evictions++;
        return victim;
    }

    void writeback(uint32_t idx, int way) {
        auto& line = sets_[idx].lines[way];
        if (line.valid && line.dirty && wp == WritePolicy::WRITE_BACK) {
            // Reconstruir dirección base del bloque
            Addr base = (line.tag << tag_shift_) | (idx << offset_bits_);
            for (uint32_t i = 0; i < block_size; i++)
                mem.writeByte(base + i, line.data[i]);
        }
    }

    void fetchBlock(Addr addr, uint32_t idx, uint32_t tag, int way) {
        Addr base = blockBase(addr);
        auto& line = sets_[idx].lines[way];
        line.tag   = tag;
        line.valid = true;
        line.dirty = false;
        line.data.resize(block_size);
        for (uint32_t i = 0; i < block_size; i++)
            line.data[i] = mem.readByte(base + i);
        // Registrar en orden de acceso
        sets_[idx].order.push_back(way);
    }

    void updateLRU(uint32_t idx, int way) {
        if (rp != ReplacePolicy::LRU) return;
        auto& q = sets_[idx].order;
        auto it = std::find(q.begin(), q.end(), way);
        if (it != q.end()) q.erase(it);
        q.push_back(way);
    }

    uint32_t extractWord(const std::vector<uint8_t>& blk, uint32_t off) const {
        uint32_t v = 0;
        for (int i = 0; i < 4; i++) v |= (uint32_t)blk[off+i] << (8*i);
        return v;
    }
    void insertWord(std::vector<uint8_t>& blk, uint32_t off, uint32_t v) {
        for (int i = 0; i < 4; i++) blk[off+i] = (v >> (8*i)) & 0xFF;
    }
};
