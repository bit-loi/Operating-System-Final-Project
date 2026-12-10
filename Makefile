CC ?= cc
CFLAGS ?= -std=c11 -O2 -Wall -Wextra
LDLIBS ?= -lm

scheduler: scheduler.c
	$(CC) $(CFLAGS) -o $@ scheduler.c $(LDLIBS)

clean:
	$(RM) scheduler scheduler.exe

.PHONY: clean
