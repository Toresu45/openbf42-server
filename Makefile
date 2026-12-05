PREFIX ?= /usr/local
CPPFLAGS += -Isrc -Ivendor/minilzo
CXXFLAGS ?= -O2
CFLAGS ?= -O2
CORE := ai_startup conquest game_mods mod_extension rfa vfs network_bitstream player_input input_host neo_equipment main
OBJECTS := $(addprefix build/,$(addsuffix .o,$(CORE)))

ifeq ($(shell uname -s),Darwin)
JSC_LIBS := -framework JavaScriptCore
else
JSC_CFLAGS = $(shell pkg-config --cflags javascriptcoregtk-4.1)
JSC_LIBS = $(shell pkg-config --libs javascriptcoregtk-4.1 libcrypto)
endif

.PHONY: all radio test test-input-sanitized install
all: build/openbf42-headless radio
radio: build/bf42radiod

build:
	mkdir -p $@

build/%.o: src/%.cpp | build
	$(CXX) $(CPPFLAGS) $(JSC_CFLAGS) $(CXXFLAGS) -std=c++17 -ffp-contract=off -MMD -MP -c $< -o $@

build/minilzo.o: vendor/minilzo/minilzo.c | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

build/openbf42-headless: $(OBJECTS) build/minilzo.o
	$(CXX) $(CXXFLAGS) $(LDFLAGS) $^ $(JSC_LIBS) -pthread -o $@

build/bf42radiod: vendor/BF42Radio/daemon/bfradiod.c vendor/BF42Radio/src/protocol.h | build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -std=c99 $< -o $@

build/test-player-input: tests/player_input.cpp build/player_input.o build/network_bitstream.o
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -std=c++17 $(LDFLAGS) $^ -o $@

build/test-player-input-sanitized: tests/player_input.cpp src/player_input.cpp src/network_bitstream.cpp src/player_input.hpp src/network_bitstream.hpp src/network_read_error.hpp | build
	$(CXX) $(CPPFLAGS) -std=c++17 -O1 -g -ffp-contract=off -fsanitize=address,undefined -fno-sanitize-recover=all $(filter %.cpp,$^) -o $@

test-input-sanitized: build/test-player-input-sanitized
	build/test-player-input-sanitized

test: all build/test-player-input
	build/test-player-input
	python3 -m unittest discover -s tests -v

install: all
	install -d "$(DESTDIR)$(PREFIX)/bin"
	install -m 0755 bin/openbf42-server bin/prepare-neo build/openbf42-headless build/bf42radiod "$(DESTDIR)$(PREFIX)/bin/"

-include $(OBJECTS:.o=.d) build/minilzo.d
