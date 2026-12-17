CC := gcc
CFLAGS := -std=c11 -Wall -Wextra -Wpedantic -Werror -O2 -Iinclude

.PHONY: all test clean

all: ecc-ram

ecc-ram: src/main.c src/ecc_ram.c include/ecc_ram.h
	$(CC) $(CFLAGS) src/main.c src/ecc_ram.c -o ecc-ram

test: tests/test_ecc_ram.c src/ecc_ram.c include/ecc_ram.h
	$(CC) $(CFLAGS) tests/test_ecc_ram.c src/ecc_ram.c -o test_ecc_ram
	./test_ecc_ram

clean:
	rm -f ecc-ram test_ecc_ram
	rm -rf build
