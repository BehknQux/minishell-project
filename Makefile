CC = gcc
CFLAGS = -std=c11 -Wall -Wextra -Wpedantic -D_POSIX_C_SOURCE=200809L -Iinclude

SRC = $(wildcard src/*.c)
OBJ = $(SRC:.c=.o)
# helper for the unlink-while-open demo (Student 3), built only once the file exists
DEMO = $(patsubst %.c,%,$(wildcard tests/unlink_demo.c))

all: minishell

minishell: $(OBJ)
	$(CC) $(CFLAGS) -o $@ $(OBJ)

src/%.o: src/%.c $(wildcard include/*.h)
	$(CC) $(CFLAGS) -c $< -o $@

unlink_demo: tests/unlink_demo

tests/unlink_demo: tests/unlink_demo.c
	$(CC) $(CFLAGS) -o $@ $<

test: minishell $(DEMO)
	bash tests/test_suite.sh

clean:
	rm -f minishell src/*.o tests/unlink_demo

.PHONY: all unlink_demo test clean
