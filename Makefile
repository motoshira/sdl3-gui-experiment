CC ?= cc
CFLAGS ?= -O2 -g
CFLAGS += -std=c11 -Wall -Wextra -Wpedantic -Isrc $(shell pkg-config --cflags sdl3 sdl3-ttf)
LDLIBS += $(shell pkg-config --libs sdl3 sdl3-ttf) -lm

SRC := $(wildcard src/*.c src/*/*.c src/*/*/*.c)
HDR := $(wildcard src/*.h src/*/*.h src/*/*/*.h)
OBJ := $(SRC:src/%.c=build/%.o)
BIN := build/sdl3-gui

$(BIN): $(OBJ)
	$(CC) $(OBJ) -o $@ $(LDLIBS)

build/%.o: src/%.c $(HDR)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

run: $(BIN)
	./$(BIN)

capture: $(BIN)
	@mkdir -p captures
	./$(BIN) --capture captures/m1_dark.bmp --dark
	./$(BIN) --capture captures/m1_light.bmp --light
	./$(BIN) --capture captures/m2_typography_dark.bmp --dark --route typography --size 1280x960
	./$(BIN) --capture captures/m2_typography_light.bmp --light --route typography --size 1280x960

clean:
	rm -rf build

.PHONY: run capture clean
