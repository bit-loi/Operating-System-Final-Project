CC ?= cc
CFLAGS ?= -std=c11 -O2 -Wall -Wextra
CPPFLAGS ?= -Isrc
LDLIBS ?= -lm

SRCS := $(wildcard src/*.c)
OBJS := $(SRCS:.c=.o)
HEADERS := $(wildcard src/*.h)

scheduler: $(OBJS)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $(OBJS) $(LDLIBS)

src/%.o: src/%.c $(HEADERS)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c -o $@ $<

clean:
	$(RM) scheduler scheduler.exe $(OBJS)

.PHONY: clean
