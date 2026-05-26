#pragma once
#include <vector>
#include <cstdint>
#include "isa.hpp"

// ============================================================
//  Macros de codificación de instrucciones RV32I
// ============================================================
static constexpr Word mk_ADDI(int rd, int rs1, int imm) {
    return (Word)(((imm & 0xFFF) << 20) | (rs1 << 15) | (0b000 << 12) | (rd << 7) | 0x13);
}
static constexpr Word mk_ADD(int rd, int rs1, int rs2) {
    return (Word)((rs2 << 20) | (rs1 << 15) | (0b000 << 12) | (rd << 7) | 0x33);
}
static constexpr Word mk_SUB(int rd, int rs1, int rs2) {
    return (Word)((0x20 << 25) | (rs2 << 20) | (rs1 << 15) | (0b000 << 12) | (rd << 7) | 0x33);
}
static constexpr Word mk_LUI(int rd, int imm20) {
    return (Word)(((imm20 & 0xFFFFF) << 12) | (rd << 7) | 0x37);
}
static constexpr Word mk_LW(int rd, int rs1, int imm) {
    return (Word)(((imm & 0xFFF) << 20) | (rs1 << 15) | (0b010 << 12) | (rd << 7) | 0x03);
}
static constexpr Word mk_SW(int rs2, int rs1, int imm) {
    int i11_5 = (imm >> 5) & 0x7F, i4_0 = imm & 0x1F;
    return (Word)((i11_5 << 25) | (rs2 << 20) | (rs1 << 15) | (0b010 << 12) | (i4_0 << 7) | 0x23);
}
static constexpr Word mk_BEQ(int rs1, int rs2, int off) {
    int b12=(off>>12)&1, b11=(off>>11)&1, b10_5=(off>>5)&0x3F, b4_1=(off>>1)&0xF;
    return (Word)((b12<<31)|(b10_5<<25)|(rs2<<20)|(rs1<<15)|(0b000<<12)|(b4_1<<8)|(b11<<7)|0x63);
}
static constexpr Word mk_BNE(int rs1, int rs2, int off) {
    int b12=(off>>12)&1, b11=(off>>11)&1, b10_5=(off>>5)&0x3F, b4_1=(off>>1)&0xF;
    return (Word)((b12<<31)|(b10_5<<25)|(rs2<<20)|(rs1<<15)|(0b001<<12)|(b4_1<<8)|(b11<<7)|0x63);
}
static constexpr Word mk_BLT(int rs1, int rs2, int off) {
    int b12=(off>>12)&1, b11=(off>>11)&1, b10_5=(off>>5)&0x3F, b4_1=(off>>1)&0xF;
    return (Word)((b12<<31)|(b10_5<<25)|(rs2<<20)|(rs1<<15)|(0b100<<12)|(b4_1<<8)|(b11<<7)|0x63);
}
static constexpr Word mk_BGE(int rs1, int rs2, int off) {
    int b12=(off>>12)&1, b11=(off>>11)&1, b10_5=(off>>5)&0x3F, b4_1=(off>>1)&0xF;
    return (Word)((b12<<31)|(b10_5<<25)|(rs2<<20)|(rs1<<15)|(0b101<<12)|(b4_1<<8)|(b11<<7)|0x63);
}
static constexpr Word mk_SLLI(int rd, int rs1, int shamt) {
    return (Word)(((shamt & 0x1F) << 20) | (rs1 << 15) | (0b001 << 12) | (rd << 7) | 0x13);
}
static constexpr Word mk_JAL(int rd, int off) {
    int b20=(off>>20)&1, b10_1=(off>>1)&0x3FF, b11=(off>>11)&1, b19_12=(off>>12)&0xFF;
    return (Word)((b20<<31)|(b10_1<<21)|(b11<<20)|(b19_12<<12)|(rd<<7)|0x6F);
}
static constexpr Word ECALL_INSTR = 0x00000073;

// Aliases de registros
static const int rx0=0, rx1=1, rx2=2, rx3=3, rx4=4, rx5=5, rx6=6, rx7=7;
static const int rx8=8, rx9=9, rx10=10, rx11=11, rx12=12, rx13=13, rx14=14, rx15=15;
static const int rx16=16, rx17=17, rx18=18, rx19=19, rx20=20, rx21=21, rx22=22, rx23=23;
static const int rx24=24, rx25=25, rx26=26, rx27=27, rx28=28, rx29=29, rx30=30, rx31=31;
static const int rsp=2, ra0=10;

// ============================================================
//  Benchmark 1: Fibonacci iterativo
//  fib(n) con n en x10, resultado en x10
//  fib(10) = 55
// ============================================================
inline std::vector<Word> fibonacci_program(int n = 10) {
    // Registros: x10=n, x5=a, x6=b, x7=temp, x8=i
    // Loop: temp=a+b; a=b; b=temp; i++; if i<n goto loop
    // [0]  ADDI x10, x0, n
    // [1]  ADDI x5,  x0, 0       a=0
    // [2]  ADDI x6,  x0, 1       b=1
    // [3]  ADDI x8,  x0, 0       i=0
    // [4]  BGE  x8, x10, +6*4    if i>=n goto [10]
    // [5]  ADD  x7, x5, x6       temp=a+b
    // [6]  ADDI x5, x6, 0        a=b
    // [7]  ADDI x6, x7, 0        b=temp
    // [8]  ADDI x8, x8, 1        i++
    // [9]  JAL  x0, -5*4         goto [4]
    // [10] ADDI x10, x5, 0       resultado=a
    // [11] ECALL
    return {
        mk_ADDI(rx10, rx0, n),
        mk_ADDI(rx5,  rx0, 0),
        mk_ADDI(rx6,  rx0, 1),
        mk_ADDI(rx8,  rx0, 0),
        mk_BGE (rx8, rx10, 6*4),
        mk_ADD (rx7, rx5, rx6),
        mk_ADDI(rx5, rx6, 0),
        mk_ADDI(rx6, rx7, 0),
        mk_ADDI(rx8, rx8, 1),
        mk_JAL (rx0, -5*4),
        mk_ADDI(rx10, rx5, 0),
        ECALL_INSTR,
    };
}

// ============================================================
//  Benchmark 2: Bubble Sort — 8 enteros en dirección 'base'
//  Algoritmo in-place, resultado: array ordenado ascendentemente
//  base debe cargarse externamente antes de llamar (ej: 0x2000)
// ============================================================
inline std::vector<Word> bubble_sort_program(uint32_t base_addr = 0x2000) {
    // LUI x20, upper(base) para cargar la dirección base
    uint32_t upper = (base_addr >> 12) & 0xFFFFF;
    // Registros: x20=base, x21=i, x22=j(bytes), x23=N, x4=N-1, x3=límite
    //            x5=addr_j, x6=a[j], x7=a[j+1]
    // [0]  LUI  x20, upper      x20 = base_addr
    // [1]  ADDI x23, x0, 8      N=8
    // [2]  ADDI x21, x0, 0      i=0
    // [3]  ADDI x4, x23, -1     x4=N-1       ← OUTER LOOP START
    // [4]  BGE  x21, x4, +15*4  if i>=N-1 → fin
    // [5]  ADDI x22, x0, 0      j_bytes=0
    // [6]  SUB  x3, x4, x21     x3=N-1-i     ← INNER LOOP START
    // [7]  BGE  x22, x3, +9*4   if j>=limit → next i
    // [8]  ADD  x5, x20, x22    addr=base+j
    // [9]  LW   x6, x5, 0       a[j]
    // [10] LW   x7, x5, 4       a[j+1]
    // [11] BGE  x7, x6, +4*4    if a[j+1]>=a[j] → no swap
    // [12] SW   x7, x5, 0       swap: mem[addr]=a[j+1]
    // [13] SW   x6, x5, 4                     mem[addr+4]=a[j]
    // [14] ADDI x22, x22, 4     j+=4
    // [15] JAL  x0, -9*4        goto inner loop [6]
    // [16] ADDI x21, x21, 1     i++
    // [17] JAL  x0, -14*4       goto outer loop [3]
    // [18] ECALL
    return {
        mk_LUI (rx20, upper),
        mk_ADDI(rx23, rx0, 8),
        mk_ADDI(rx21, rx0, 0),
        mk_ADDI(rx4, rx23, -1),        // [3] x4 = N-1            OUTER_START
        mk_BGE (rx21, rx4, 15*4),      // [4] if i>=N-1 → [19]
        mk_ADDI(rx22, rx0, 0),         // [5] j_bytes = 0
        mk_SUB (rx3, rx4, rx21),       // [6] x3 = N-1-i          INNER_START
        mk_SLLI(rx3, rx3, 2),          // [7] x3 = (N-1-i)*4 (bytes)
        mk_BGE (rx22, rx3, 9*4),       // [8] if j>=limit → [17]
        mk_ADD (rx5, rx20, rx22),      // [9] addr = base + j
        mk_LW  (rx6, rx5, 0),          // [10] x6 = a[j]
        mk_LW  (rx7, rx5, 4),          // [11] x7 = a[j+1]
        mk_BGE (rx7, rx6, 3*4),        // [12] if a[j+1]>=a[j] → [15]
        mk_SW  (rx7, rx5, 0),          // [13] swap
        mk_SW  (rx6, rx5, 4),          // [14]
        mk_ADDI(rx22, rx22, 4),        // [15] j += 4
        mk_JAL (rx0, -10*4),           // [16] goto [6] INNER_START
        mk_ADDI(rx21, rx21, 1),        // [17] i++
        mk_JAL (rx0, -15*4),           // [18] goto [3] OUTER_START
        ECALL_INSTR,                   // [19]
    };
}

// ============================================================
//  Benchmark 3: Suma de array
//  'count' enteros de 4 bytes en 'base_addr', resultado en x10
//  Intensivo en memoria: mide hit rate de caché
// ============================================================
inline std::vector<Word> array_sum_program(int count = 64,
                                            uint32_t base_addr = 0x3000) {
    uint32_t upper = (base_addr >> 12) & 0xFFFFF;
    // Registros: x20=ptr, x21=count, x22=suma, x23=tmp
    // [0]  LUI  x20, upper      ptr=base_addr
    // [1]  ADDI x21, x0, count  count
    // [2]  ADDI x22, x0, 0      suma=0
    // [3]  BEQ  x21, x0, +4*4  if count==0 → fin    ← LOOP
    // [4]  LW   x23, x20, 0    tmp = *ptr
    // [5]  ADD  x22, x22, x23  suma += tmp
    // [6]  ADDI x20, x20, 4    ptr++
    // [7]  ADDI x21, x21, -1   count--
    // [8]  JAL  x0, -5*4       goto [3]
    // [9]  ADDI x10, x22, 0    resultado
    // [10] ECALL
    return {
        mk_LUI (rx20, upper),
        mk_ADDI(rx21, rx0, count),
        mk_ADDI(rx22, rx0, 0),
        mk_BEQ (rx21, rx0, 6*4),    // [3] if count==0 → [9] ADDI x10
        mk_LW  (rx23, rx20, 0),     // [4]
        mk_ADD (rx22, rx22, rx23),  // [5]
        mk_ADDI(rx20, rx20, 4),     // [6]
        mk_ADDI(rx21, rx21, -1),    // [7]
        mk_JAL (rx0, -5*4),         // [8] goto [3] BEQ
        mk_ADDI(rx10, rx22, 0),     // [9]
        ECALL_INSTR,                // [10]
    };
}
