CC = gcc
CFLAGS = -std=c11 -Wall -Wextra -Wpedantic -D_POSIX_C_SOURCE=200809L -Iinclude

SRC = $(wildcard src/*.c)
OBJ = $(SRC:.c=.o)

all: minishell

minishell: $(OBJ)
	$(CC) $(CFLAGS) -o $@ $(OBJ)

src/%.o: src/%.c $(wildcard include/*.h)
	$(CC) $(CFLAGS) -c $< -o $@

test: minishell
	bash tests/test_suite.sh

clean:
	rm -f minishell src/*.o

.PHONY: all test clean
