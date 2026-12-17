# Compila o exemplo MNIST e roda no ISS:  make run [IMG=N]
#
# IMG escolhe a imagem (0 a 99) de sw/mnist/mnist_int8/vetores_teste.npz que
# vai para a memória; gerar imagem.c precisa de Python com NumPy.
CROSS   ?= riscv-none-elf-
ifeq ($(OS),Windows_NT)
PYTHON  ?= python
else
PYTHON  ?= python3
endif
IMG     ?= 0
MNIST   := ../../../sw/mnist/mnist_int8
CFLAGS  := -march=rv32imac_zicsr -mabi=ilp32 -O2 -Wall -ffreestanding -nostdlib -nostartfiles -I$(MNIST)
ISS     := ../../build/iss
FONTES  := crt0.S main.c imagem.c inferencia_ext.c $(MNIST)/inferencia_int8.c

all: mnist.elf mnist.dis

# Liga sempre, junto com imagem.c: um make com datas de 1 s de resolução
# (o mingw32-make) não percebe uma troca de IMG feita no mesmo segundo.
mnist.elf: $(FONTES) $(MNIST)/modelo_int8.h xqnn.h link.ld FORCE
	$(CROSS)gcc $(CFLAGS) -T link.ld -Wl,-Map=mnist.map -o $@ $(FONTES) -lgcc

imagem.c: FORCE
	$(PYTHON) gera_imagem.py $(IMG) --saida $@

mnist.dis: mnist.elf
	$(CROSS)objdump -d $< > $@

# As duas inferências somam ~10 milhões de instruções, o limite padrão do ISS.
run: mnist.elf
	$(ISS) mnist.elf --stats --max-insns 30000000

trace: mnist.elf
	$(ISS) mnist.elf --trace mnist.trace --max-insns 30000000

clean:
	rm -f mnist.elf mnist.dis mnist.map mnist.trace imagem.c

FORCE:

.PHONY: all run trace clean FORCE
