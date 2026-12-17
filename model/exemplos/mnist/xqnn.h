/*
 * Intrínsecos das instruções custom (especificação, seção 4), via .insn.
 * PROVISÓRIO: os oficiais são da biblioteca da M4.2, em sw/.
 *
 * Tudo é asm volatile: o compilador não conhece o acumulador da mac
 * (CSR macacc, 0x7C0) e não pode reordenar, duplicar nem eliminar estes
 * acessos (risco R7).
 */
#ifndef XQNN_H
#define XQNN_H

#include <stdint.h>

/* ACC <- v */
static inline void acc_carrega(int32_t v)
{
    asm volatile("csrw 0x7c0, %0" : : "r"(v));
}

/* lê o ACC */
static inline int32_t acc_le(void)
{
    int32_t v;
    asm volatile("csrr %0, 0x7c0" : "=r"(v));
    return v;
}

/* ACC <- ACC + a * b, com rd = x0: só o acumulador importa no laço. */
static inline void mac_acc(int32_t a, int32_t b)
{
    asm volatile(".insn r 0x0B, 0x0, 0x00, x0, %0, %1" : : "r"(a), "r"(b));
}

/* Satura x em n bits com sinal (n = 0: sem saturação). */
static inline int32_t sat(int32_t x, int32_t n)
{
    int32_t r;
    asm volatile(".insn r 0x0B, 0x1, 0x00, %0, %1, %2" : "=r"(r) : "r"(x), "r"(n));
    return r;
}

/* Zera x se negativo. */
static inline int32_t relu(int32_t x)
{
    int32_t r;
    asm volatile(".insn r 0x0B, 0x2, 0x00, %0, %1, x0" : "=r"(r) : "r"(x));
    return r;
}

#endif
