/*
 * Exemplo para o ISS: classifica um dígito MNIST com a CNN int8 de
 * sw/mnist/mnist_int8, em duas versões, e compara o custo:
 *   - sem extensões: sw/mnist/mnist_int8/inferencia_int8.c, só RV32IMAC;
 *   - com extensões: inferencia_ext.c, a mesma inferência com mac, sat e relu.
 * Os pesos (modelo_int8.h) e a versão sem extensões são compilados de
 * sw/mnist/mnist_int8, sem cópia.
 *
 * A imagem de entrada está na memória de dados, na seção .imagem, que o
 * link.ld põe no início da DMEM (0x1000_0000): 784 bytes, um pixel uint8
 * (0 a 255) por byte, em ordem de linhas. O programa lê a imagem dali, roda
 * as duas inferências e imprime o dígito previsto. Trocar a imagem é trocar
 * esses 784 bytes; "make run IMG=N" gera imagem.c com a imagem N dos vetores
 * de teste, junto com o rótulo e os logits que o PC calculou para ela.
 *
 * Código de saída: 0 se as duas versões dão logits iguais, bit a bit, aos do
 * PC; 1 se não. Errar o dígito não é falha do programa: a rede erra 2 das
 * 100 imagens.
 */
#include <stdint.h>

#define CONSOLE (*(volatile uint32_t *)0x20000000u)

/* imagem.c, gerado por gera_imagem.py */
extern const uint8_t mnist_imagem[784];
extern const int32_t mnist_ref_indice, mnist_ref_rotulo, mnist_ref_previsao;
extern const int32_t mnist_ref_logits[10];

/* sw/mnist/mnist_int8/inferencia_int8.c e inferencia_ext.c */
int mnist_inferir_int8(const uint8_t imagem[784], int32_t logits[10]);
int mnist_inferir_ext(const uint8_t imagem[784], int32_t logits[10]);

static void putc_(char c) { CONSOLE = (uint8_t)c; }

static void puts_(const char *s)
{
    while (*s)
        putc_(*s++);
}

static void putu(uint32_t v)
{
    char b[11];
    int i = 10;
    b[i] = 0;
    do {
        b[--i] = (char)('0' + v % 10);
        v /= 10;
    } while (v);
    puts_(b + i);
}

static void puti(int32_t v)
{
    if (v < 0) {
        putc_('-');
        putu((uint32_t)-v);
    } else {
        putu((uint32_t)v);
    }
}

/* v / 100 com duas casas: 1234 -> "12.34" */
static void put_centesimos(uint32_t v)
{
    putu(v / 100);
    putc_('.');
    putc_((char)('0' + v / 10 % 10));
    putc_((char)('0' + v % 10));
}

static inline uint32_t instret(void)
{
    uint32_t v;
    asm volatile("csrr %0, minstret" : "=r"(v));
    return v;
}

static inline uint32_t ciclos(void)
{
    uint32_t v;
    asm volatile("csrr %0, mcycle" : "=r"(v));
    return v;
}

/* Desenha a imagem no console, um caractere por pixel, do claro ao escuro. */
static void desenha(const uint8_t *img)
{
    static const char tons[] = " .:-=+*#%@";
    for (int r = 0; r < 28; r++) {
        for (int c = 0; c < 28; c++)
            putc_(tons[img[r * 28 + c] * 10 / 256]);
        putc_('\n');
    }
}

typedef struct {
    int32_t  logits[10];
    int      previsto;
    uint32_t instrucoes;
    uint32_t ciclos;
} medida_t;

static void mede(int (*inferir)(const uint8_t *, int32_t *), medida_t *m)
{
    uint32_t i0 = instret(), c0 = ciclos();
    m->previsto = inferir(mnist_imagem, m->logits);
    m->ciclos = ciclos() - c0;
    m->instrucoes = instret() - i0;
}

static void put_custo(const char *nome, const medida_t *m)
{
    puts_(nome);
    putu(m->instrucoes);
    puts_(" instrucoes, ");
    putu(m->ciclos);
    puts_(" ciclos\n");
}

int main(void)
{
    medida_t sem, com;
    int iguais = 1;

    puts_("MNIST int8 no RISC-V: imagem ");
    puti(mnist_ref_indice);
    puts_(" dos vetores de teste, em 0x");
    for (int s = 28; s >= 0; s -= 4)
        putc_("0123456789abcdef"[((uint32_t)mnist_imagem >> s) & 0xf]);
    puts_("\n");
    desenha(mnist_imagem);

    mede(mnist_inferir_int8, &sem);
    mede(mnist_inferir_ext, &com);

    puts_("logits (int32), sem e com extensoes:\n");
    for (int i = 0; i < 10; i++) {
        puts_("  ");
        putc_((char)('0' + i));
        puts_(": ");
        puti(sem.logits[i]);
        puts_("  ");
        puti(com.logits[i]);
        if (sem.logits[i] != mnist_ref_logits[i] || com.logits[i] != mnist_ref_logits[i]) {
            puts_("  <- PC calculou ");
            puti(mnist_ref_logits[i]);
            iguais = 0;
        }
        puts_(i == sem.previsto ? "  <- previsto\n" : "\n");
    }

    puts_("digito previsto: ");
    puti(sem.previsto);
    puts_(", rotulo: ");
    puti(mnist_ref_rotulo);
    puts_(sem.previsto == mnist_ref_rotulo ? " (acertou)\n" : " (errou)\n");

    puts_("custo da inferencia:\n");
    put_custo("  sem extensoes (RV32IMAC): ", &sem);
    put_custo("  com mac/sat/relu        : ", &com);
    puts_("  instrucoes: ");
    put_centesimos((uint32_t)((uint64_t)sem.instrucoes * 100 / com.instrucoes));
    puts_("x menos, reducao de ");
    put_centesimos((uint32_t)((uint64_t)(sem.instrucoes - com.instrucoes) * 10000 / sem.instrucoes));
    puts_("%\n");
    puts_("  (no ISS cada instrucao conta um ciclo; ciclos reais so no RTL)\n");

    if (!iguais || sem.previsto != mnist_ref_previsao || com.previsto != mnist_ref_previsao) {
        puts_("ERRO: resultado diferente do calculado no PC\n");
        return 1;
    }
    puts_("logits das duas versoes iguais aos calculados no PC\n");
    return 0;
}
