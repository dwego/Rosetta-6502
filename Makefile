CC ?= clang

CFLAGS := \
	-Iinclude \
	-Isrc/utils \
	-Wall \
	-Wextra \
	-g

CFLAGS += $(shell sdl2-config --cflags)

LDFLAGS := -lncurses $(shell sdl2-config --libs)

SRCS := $(shell find . \
	-name '*.c' \
	-not -path './tests/*' \
	-not -path './libs/*' \
	-not -path './scripts/*' \
	-not -path './build/*')

OBJS := $(SRCS:%=build/%.o)

EXEC := main

.PHONY: all
all: $(EXEC)

$(EXEC): $(OBJS)
	$(CC) $(OBJS) -o $@ $(LDFLAGS)

build/%.c.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

.PHONY: game
game: $(EXEC)
	@mkdir -p build
	ca65 examples/02-game/game.asm -o build/game.o
	ld65 build/game.o -C examples/02-game/game.cfg -o build/game.bin
	./$(EXEC) --bin build/game.bin --video

.PHONY: test
test:
	$(MAKE) -C tests clean
	$(MAKE) -C tests
	./tests/test

.PHONY: clean
clean:
	rm -rf build
	rm -f $(EXEC)
	$(MAKE) -C tests clean