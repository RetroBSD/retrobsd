CC ?= cc
CPPFLAGS ?=
CFLAGS ?= -O2 -Wall -Wextra
LDFLAGS ?= -static

SRCS := $(wildcard src/*.c)
OBJS := $(SRCS:.c=.o)

all: posix

posix: $(OBJS)
	$(CC) $(CFLAGS) -o $@ $(OBJS) $(LDFLAGS)

%.o: %.c
	$(CC) $(CFLAGS) $(CPPFLAGS) -c $< -o $@

src/hal.o: src/hal.c
	$(CC) $(CFLAGS) -I ../../include -c $< -o $@

clean:
	rm -f posix $(OBJS)
