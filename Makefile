CC = gcc
CFLAGS = $(shell pkg-config --cflags gtk4-layer-shell-0 gtk4)
LIBS = $(shell pkg-config --libs gtk4-layer-shell-0 gtk4)
SRCS = main.c $(wildcard modules/*/*.c)

all:
	$(CC) $(CFLAGS) $(LIBS) $(SRCS) -o top-bar

clean:
	rm -f top-bar
