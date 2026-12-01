CC = gcc
CFLAGS = -Wall -Wextra -g
LDFLAGS = -pthread

all: servidor cliente

servidor: servidor.c
	$(CC) $(CFLAGS) -o servidor servidor.c $(LDFLAGS)

cliente: cliente.c
	$(CC) $(CFLAGS) -o cliente cliente.c

dataset:
	chmod +x generar_dataset.sh
	./generar_dataset.sh

clean:
	rm -f servidor cliente