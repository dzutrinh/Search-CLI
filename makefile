CC=cc
CFLAGS=-O2 -Wall -Wextra -std=c99
LFLAGS=-lm

ifeq ($(OS),Windows_NT)
	CC=gcc
	BIN=search-cli.exe
	TEST_BIN=search-cli-test.exe
	TEST_RUN=$(TEST_BIN)
	RM=del
	LFLAGS+=-s
else
	BIN=search-cli
	TEST_BIN=search-cli-test
	TEST_RUN=./$(TEST_BIN)
	RM=rm -f
endif

HEADERS=search-cli.h term.h text.h gradient.h data.h search.h grid.h render.h pet.h ui.h cmds.h

all: $(BIN)

$(BIN): search-cli.c $(HEADERS)
	$(CC) $(CFLAGS) $< -o $(BIN) $(LFLAGS)

$(TEST_BIN): test.c $(HEADERS)
	$(CC) $(CFLAGS) $< -o $(TEST_BIN) $(LFLAGS)

test: $(TEST_BIN)
	$(TEST_RUN)

clean:
	$(RM) $(BIN) $(TEST_BIN)

.PHONY: all test clean
