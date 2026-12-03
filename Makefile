PREFIX ?= /usr/local
CPPFLAGS += -Isrc -Ivendor/minilzo
CXXFLAGS ?= -O2
CFLAGS ?= -O2
CORE := ai_startup conquest game_mods mod_extension rfa vfs main
OBJECTS := $(addprefix build/,$(addsuffix .o,$(CORE)))

ifeq ($(shell uname -s),Darwin)
JSC_LIBS := -framework JavaScriptCore
else
JSC_CFLAGS = $(shell pkg-config --cflags javascriptcoregtk-4.1)
JSC_LIBS = $(shell pkg-config --libs javascriptcoregtk-4.1 libcrypto)
endif

.PHONY: all radio test install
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

test: all
	python3 -m unittest discover -s tests -v

install: all
	install -d "$(DESTDIR)$(PREFIX)/bin"
	install -m 0755 bin/openbf42-server build/openbf42-headless build/bf42radiod "$(DESTDIR)$(PREFIX)/bin/"

-include $(OBJECTS:.o=.d) build/minilzo.d
