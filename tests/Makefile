CC ?= cc

CPPFLAGS := \
	-I../include \
	-I../src/utils \
	-I../src/video \
	-I./include \
	-I./instructions/adc \
	-I./instructions/cpu \
	-I./instructions/atari \
	-I./instructions/ld \
	-I./instructions/rt \
	-I./instructions/st \
	-I../libs/unity/src

CFLAGS := \
	-std=c11 \
	-Wall \
	-Wextra \
	-Wpedantic \
	-g

BUILD_DIR := build
EXEC := test

UNITY_SRC := ../libs/unity/src/unity.c
CONFIG_SRC := ../include/config.c

CORE_SRCS := $(shell find ../src \
	-name '*.c' \
	-not -path '../src/main.c' \
	-not -path '../src/utils/render_ram.c' \
	-not -path '../src/video/video.c' \
	-not -path '../src/monitor/window.c')

TEST_SRCS := $(shell find . \
	-name '*.c' \
	-not -path './build/*')

CORE_OBJS := $(patsubst ../%.c,$(BUILD_DIR)/core/%.o,$(CORE_SRCS))
CONFIG_OBJ := $(BUILD_DIR)/core/include/config.o
UNITY_OBJ := $(BUILD_DIR)/unity/unity.o
TEST_OBJS := $(patsubst ./%.c,$(BUILD_DIR)/tests/%.o,$(TEST_SRCS))

OBJS := \
	$(CORE_OBJS) \
	$(CONFIG_OBJ) \
	$(UNITY_OBJ) \
	$(TEST_OBJS)

.PHONY: all
all: $(EXEC)

$(EXEC): $(OBJS)
	$(CC) $(OBJS) -o $@

$(BUILD_DIR)/core/%.o: ../%.c
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

$(CONFIG_OBJ): $(CONFIG_SRC)
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/unity/unity.o: $(UNITY_SRC)
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/tests/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

.PHONY: run
run: $(EXEC)
	./$(EXEC)

.PHONY: clean
clean:
	rm -rf $(BUILD_DIR)
	rm -f $(EXEC)