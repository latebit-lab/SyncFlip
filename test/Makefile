# Host test of the SyncFlip core:  make -C test
CFLAGS ?= -std=c99 -Wall -Wextra -Werror -pedantic -O1
SRC = $(wildcard ../src/*.c) test_syncflip.c

test: test_syncflip
	./test_syncflip

test_syncflip: $(SRC) ../include/*.h
	$(CC) $(CFLAGS) -I../include $(SRC) -o $@

clean:
	rm -f test_syncflip

.PHONY: test clean
