CC ?= cc
FLEX ?= flex
CFLAGS ?= -std=c11 -Wall -Wextra -Wpedantic -O2

.PHONY: all clean test

all: bugzero

scanner.c: lexer.l lang.h
	$(FLEX) -o $@ lexer.l

bugzero: compiler.c ast.c eval.c value.c ir.c icg.c opt.c codegen.c scanner.c \
         lang.h ast.h eval.h value.h ir.h icg.h opt.h vm.h codegen.h
	$(CC) $(CFLAGS) compiler.c ast.c eval.c value.c ir.c icg.c opt.c codegen.c scanner.c -o $@

test: bugzero
	sh tests/run-tests.sh

clean:
	rm -f bugzero bugzero.exe
