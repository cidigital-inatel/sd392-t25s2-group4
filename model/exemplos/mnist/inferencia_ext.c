/*
 * Inferência MNIST int8 com as instruções custom mac, sat e relu.
 *
 * É a sw/mnist/mnist_int8/inferencia_int8.c (versão sem extensões) com os
 * mesmos pesos, a mesma ordem de laços e o mesmo teste de borda, trocando só:
 *   - acc += x * w            -> mac (acumulador no CSR macacc)
 *   - if (acc <= 0) return 0  -> relu
 *   - q > 127 ? 127 : q       -> sat com n = 8
 * Assim a diferença de instruções entre as duas é só o efeito das extensões.
 * A multiplicação Q30 da requantização continua em C: a quantização atual
 * não usa escalas em potência de dois (sw/mnist/mnist_int8/README.md).
 *
 * Os logits têm de ser idênticos aos da versão sem extensões: a mac equivale
 * a mul + add (especificação, seção 4.2).
 */
#include "modelo_int8.h"
#include "xqnn.h"

/* ReLU, multiplicador Q30, arredondamento e SAT para int8. */
static int8_t ativar(int32_t acc, int32_t m)
{
    int64_t q = ((int64_t)relu(acc) * m + (INT64_C(1) << (MNIST_Q - 1))) >> MNIST_Q;
    return (int8_t)sat((int32_t)q, 8);
}

/* Calcula cada bloco 2x2 e guarda apenas o maior valor após ReLU/SAT. */
static void conv_pool(const int8_t *x, int8_t *y, int n, int ci, int co,
                      const int8_t *w, const int32_t *b, int32_t m)
{
    const int p = n / 2;
    for (int o = 0; o < co; ++o)
        for (int r = 0; r < p; ++r)
            for (int c = 0; c < p; ++c) {
                int8_t max = 0;
                for (int dr = 0; dr < 2; ++dr)
                    for (int dc = 0; dc < 2; ++dc) {
                        acc_carrega(b[o]);
                        for (int i = 0; i < ci; ++i)
                            for (int kr = 0; kr < 3; ++kr)
                                for (int kc = 0; kc < 3; ++kc) {
                                    int ir = 2*r + dr + kr - 1;
                                    int ic = 2*c + dc + kc - 1;
                                    if (ir >= 0 && ir < n && ic >= 0 && ic < n)
                                        mac_acc(x[(i*n+ir)*n+ic], w[((o*ci+i)*3+kr)*3+kc]);
                                }
                        int8_t v = ativar(acc_le(), m);
                        if (v > max) max = v;
                    }
                y[(o*p+r)*p+c] = max;
            }
}

/* Entrada: 784 pixels uint8 em ordem de linhas. Saída: dez logits int32. */
int mnist_inferir_ext(const uint8_t imagem[784], int32_t logits[10])
{
    int8_t x[784], a[8*14*14], b[16*7*7];
    for (int i = 0; i < 784; ++i)
        x[i] = (int8_t)((imagem[i]*127 + 127)/255);
    conv_pool(x,a,28,1,8,mnist_w1,mnist_b1,MNIST_M1);
    conv_pool(a,b,14,8,16,mnist_w2,mnist_b2,MNIST_M2);
    int melhor = 0;
    for (int o = 0; o < 10; ++o) {
        acc_carrega(mnist_b3[o]);
        for (int i = 0; i < 784; ++i)
            mac_acc(b[i], mnist_w3[o*784+i]);
        int32_t acc = acc_le();
        logits[o] = acc;
        if (acc > logits[melhor]) melhor = o;
    }
    return melhor;
}
