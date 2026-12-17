CC = gcc
CFLAGS = -std=c11 -Wall -Wextra -Wpedantic -O2 -g -pthread -Iinclude

CORE = src/race.c
RAYFLAGS = $(shell pkg-config --cflags --libs raylib 2>/dev/null)

.PHONY: all cli gui x11 run test debug asan tsan clean

all: cli

ifneq ($(strip $(RAYFLAGS)),)
all: gui
endif

# Build the terminal version
cli: build/quantum_cli

build/quantum_cli: $(CORE) src/cli.c include/race.h
	mkdir -p build
	$(CC) $(CFLAGS) $(CORE) src/cli.c -o $@

# Build the graphical version
gui: build/quantum_rush

build/quantum_rush: $(CORE) src/gui.c include/race.h
	mkdir -p build
	$(CC) $(CFLAGS) -DUSE_RAYLIB $(CORE) src/gui.c -o $@ $(RAYFLAGS) -lm

# Build the alternative graphical version
x11: build/quantum_x11

build/quantum_x11: $(CORE) src/gui.c include/race.h include/bitmap_font.h
	mkdir -p build
	$(CC) $(CFLAGS) $(CORE) src/gui.c -o $@ -lX11 -lm

# Run the game
run: gui
	./build/quantum_rush

# Build and run tests
build/test_race: $(CORE) tests/test_race.c include/race.h
	mkdir -p build
	$(CC) $(CFLAGS) $(CORE) tests/test_race.c -o $@

test: build/test_race
	timeout 60 ./build/test_race

# Debug build
debug:
	$(MAKE) CFLAGS='$(CFLAGS) -O0' -B cli test

# Check memory errors
asan:
	mkdir -p build
	$(CC) $(CFLAGS) -O1 -fsanitize=address,undefined $(CORE) tests/test_race.c -o build/test_asan
	ASAN_OPTIONS=detect_leaks=1 timeout 60 ./build/test_asan

# Check thread safety
tsan:
	mkdir -p build
	$(CC) $(CFLAGS) -O1 -fsanitize=thread $(CORE) tests/test_race.c -o build/test_tsan
	timeout 60 ./build/test_tsan

# Remove compiled files
clean:
	rm -rf build
