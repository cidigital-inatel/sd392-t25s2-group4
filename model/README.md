# model

Modelo de referência do processador: um simulador do conjunto de instruções (ISS) em C, com precisão de instrução, cobrindo RV32IMAC, os CSRs `mcycle` e `minstret` e as instruções customizadas `mac`, `sat` e `relu`, conforme `docs/especificacao.md`.

Dois usos:

- biblioteca chamada pelo scoreboard UVM via DPI-C, executando uma instrução por chamada e devolvendo o estado esperado (PC, instrução, registrador destino e valor, acesso à memória);
- executável autônomo que roda um programa e gera um trace em texto, para depurar programas antes de existir RTL.

Regra da frente: o modelo também pode estar errado. Ele é validado contra o Spike e a suíte `riscv-tests` no subconjunto padrão, e contra implementações independentes em C e os vetores de referência da CNN nas instruções custom.

## Arquivos

| Arquivo | Conteúdo |
|---|---|
| `iss.h` | API: `iss_init`, `iss_load_elf`, `iss_load_hex`, `iss_reset`, `iss_step` e a tupla de retire `iss_retire_t` |
| `iss.c` | Memória (IMEM, DMEM, periféricos), expansão das comprimidas, execução e formatação do trace |
| `iss_main.c` | Executável autônomo |
| `tests/test_iss.c` | Autoteste com mini-montador em C: roda sem o toolchain RISC-V |
| `Makefile` | Alvos `all`, `test`, `lib` (biblioteca para DPI-C) e `clean` |

## Como compilar e rodar

Precisa só de um compilador C (gcc no WSL/Linux; no Windows também funciona com MinGW e `mingw32-make`).

```sh
cd model
make test                                   # compila e roda o autoteste
./build/iss programa.elf                    # executa um ELF até o tohost
./build/iss --imem imem.hex --dmem dmem.hex # ou os .hex do $readmemh
./build/iss programa.elf --trace trace.log --stats
```

Opções: `--trace ARQ` (`-` para stderr), `--max-insns N`, `--reset-pc END`, `--stats`. O console sai na saída padrão. Código de saída: o do `tohost` (0 é sucesso), 2 em trap, 3 se estourar o limite de instruções.

O trace usa o formato do `--log-commits` do Spike, para comparar os dois com `diff`:

```
core   0: 3 0x0000000c (0x00b50533) x10 0x00000001
core   0: 3 0x00000104 (0xc188) mem 0x10000000 0x0000002a
```

Instruções comprimidas aparecem com os 16 bits originais, como no Spike.

## Exemplo em C

`exemplos/mnist/` roda no ISS a inferência int8 da CNN MNIST de `sw/mnist/mnist_int8/` em duas versões, com a mesma imagem, e compara o custo:

- sem extensões: `sw/mnist/mnist_int8/inferencia_int8.c`, só RV32IMAC, compilada de lá, sem cópia, assim como os pesos `modelo_int8.h`;
- com extensões: `inferencia_ext.c`, a mesma inferência, com a mesma ordem de laços e o mesmo teste de borda, trocando só `acc += x * w` por `mac`, o zerar negativos por `relu` e o teto em 127 por `sat` com `n = 8`. Os intrínsecos estão em `xqnn.h`, provisórios até a biblioteca da M4.2.

O programa lê a imagem de entrada da memória de dados, roda as duas versões e imprime a imagem, os dez logits de cada uma, o dígito previsto e as instruções e ciclos (`minstret` e `mcycle`) de cada inferência.

A imagem fica na seção `.imagem`, no início da DMEM (`0x1000_0000`): 784 bytes, um pixel `uint8` por byte, em ordem de linhas. `make run IMG=N` escolhe a imagem `N` (0 a 99) de `vetores_teste.npz`: o `gera_imagem.py` gera o `imagem.c` com ela e com o rótulo e os logits calculados no PC, e o programa confere os logits das duas versões contra esses. Gerar o `imagem.c` precisa de Python com NumPy. O `crt0.S` e o `link.ld` dali são provisórios, só para o exemplo; os oficiais são da M4.1, em `sw/common/`.

```sh
cd model && make                       # compila o ISS
cd exemplos/mnist && make run IMG=0    # compila o mnist.elf com a imagem 0 e roda no ISS
```

Saída esperada (sem o desenho da imagem e os logits):

```
MNIST int8 no RISC-V: imagem 0 dos vetores de teste, em 0x10000000
...
digito previsto: 7, rotulo: 7 (acertou)
custo da inferencia:
  sem extensoes (RV32IMAC): 5119929 instrucoes, 5119925 ciclos
  com mac/sat/relu        : 4790046 instrucoes, 4790042 ciclos
  instrucoes: 1.06x menos, reducao de 6.44%
  (no ISS cada instrucao conta um ciclo; ciclos reais so no RTL)
logits das duas versoes iguais aos calculados no PC
iss: PASSOU (tohost = 1)
```

Código de saída 0 quando os logits das duas versões batem bit a bit com os do PC. Nas 100 imagens os logits batem; a rede erra o dígito em duas delas (18 e 62), como no PC. A redução fica entre 6,43% e 6,48% nas 100 imagens. É pequena porque, no laço interno, a `mac` substitui só o `mul` e o `add` de cada produto, cerca de 12 instruções na versão sem extensões e 11 na com extensões: o resto é o teste de borda da imagem, o cálculo de endereços, as duas cargas e o controle do laço, iguais nas duas. No ISS cada instrução conta um ciclo; o ganho em ciclos de verdade sai do RTL, rodando o mesmo `mnist.elf`.

## Estado (M3.2)

Feito:

- [x] RV32I, extensões M, A (com reserva de `lr/sc`) e C (expansão para a instrução de 32 bits, PC + 2).
- [x] `mac` com acumulador no CSR `macacc` (`0x7C0`), `sat` e `relu`.
- [x] CSRs `mcycle`/`mcycleh`, `minstret`/`minstreth` e os apelidos de leitura `cycle`/`instret`.
- [x] Mapa de memória Harvard da especificação, seção 2; `console` e `tohost`.
- [x] Carga de ELF32 e de `.hex` no formato do `$readmemh`.
- [x] Executável autônomo com trace no formato do Spike.
- [x] Autoteste: 12 grupos, 71 verificações.

Falta:

- [ ] Mapa de memória configurável, para rodar programas ligados no mapa do Spike (`0x8000_0000`).
- [ ] Validação cruzada com o Spike nos `riscv-tests` (`rv32ui/um/ua/uc`), depois da M4.1.
- [ ] Camada DPI-C (`import "DPI-C"`) e integração ao scoreboard.
- [ ] Ajustar os pontos provisórios abaixo quando a especificação os fechar.

## Escolhas provisórias (a confirmar na especificação)

Onde a especificação ainda tem "A decidir", o ISS adota a escolha abaixo, marcada com `PROVISÓRIO` no código:

| Ponto | Seção | Comportamento atual do ISS |
|---|---|---|
| `ecall`, `ebreak`, instrução ilegal | 9 | Param a simulação com trap; não desviam para `mtvec` |
| Load, store ou AMO desalinhado | 10 | Para a simulação com trap |
| Acesso fora do mapa | 2 | Leitura devolve 0, escrita é ignorada, aviso no stderr |
| `sat` com `n = 0` | 4.3 | Não satura (devolve `rs1`) |
| `relu` com `rs2 != x0` | 4.4 | Ignora `rs2` |
| `funct3`/`funct7` reservados no custom-0 | 4 | Instrução ilegal |
| `mcycle` | 9 | Um ciclo por instrução; o scoreboard não compara ciclos |
