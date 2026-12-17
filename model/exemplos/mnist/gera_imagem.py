"""Gera imagem.c com uma das 100 imagens de sw/mnist/mnist_int8/vetores_teste.npz.

Uso: python gera_imagem.py INDICE [--vetores ARQ] [--saida imagem.c]

A imagem vai para a seção .imagem, que o link.ld põe no início da DMEM.
Junto vão o rótulo e a previsão e os logits que o PC calculou para ela,
para o programa conferir o próprio resultado. Só reescreve a saída se
o conteúdo mudou.
"""
import argparse
from pathlib import Path

import numpy as np

AQUI = Path(__file__).resolve().parent
VETORES = AQUI.parents[2] / 'sw' / 'mnist' / 'mnist_int8' / 'vetores_teste.npz'


def vetor(tipo, nome, valores, por_linha):
    vals = [str(int(v)) for v in valores]
    linhas = [', '.join(vals[i:i + por_linha]) for i in range(0, len(vals), por_linha)]
    return f'{tipo} {nome}[{len(vals)}] = {{\n    ' + ',\n    '.join(linhas) + '\n};\n'


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('indice', type=int)
    p.add_argument('--vetores', type=Path, default=VETORES)
    p.add_argument('--saida', type=Path, default=AQUI / 'imagem.c')
    a = p.parse_args()

    with np.load(a.vetores, allow_pickle=False) as v:
        n = len(v['imagens'])
        if not 0 <= a.indice < n:
            p.error(f'INDICE deve estar entre 0 e {n - 1}')
        img = v['imagens'][a.indice]
        rotulo = int(v['rotulos'][a.indice])
        previsao = int(v['previsoes'][a.indice])
        logits = v['logits_int32'][a.indice]

    s = (f'/* Gerado por gera_imagem.py {a.indice}: imagem {a.indice} de vetores_teste.npz. Não editar. */\n'
         '#include <stdint.h>\n\n'
         '/* Entrada da rede: 28 x 28 pixels uint8 em ordem de linhas, no início da DMEM. */\n'
         + vetor('__attribute__((section(".imagem"), aligned(4))) const uint8_t', 'mnist_imagem', img.ravel(), 28)
         + '\n/* Referência calculada no PC (quantizar.py). */\n'
         f'const int32_t mnist_ref_indice = {a.indice};\n'
         f'const int32_t mnist_ref_rotulo = {rotulo};\n'
         f'const int32_t mnist_ref_previsao = {previsao};\n'
         + vetor('const int32_t', 'mnist_ref_logits', logits, 10))

    if not a.saida.exists() or a.saida.read_text(encoding='utf-8') != s:
        a.saida.write_text(s, encoding='utf-8')


if __name__ == '__main__':
    main()
