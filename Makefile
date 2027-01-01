CXX ?= g++
CC ?= gcc
CXXFLAGS ?= -O2 -std=c++20 -Wall -Wextra -Wpedantic
CFLAGS ?= -O2 -std=gnu99
PAWN := third_party/pawn/source
PAWN_DEFS := -DPAWN_CELL_SIZE=32 -DsNAMEMAX=63 -DHAVE_STDINT_H=1 -DHAVE_INTTYPES_H=1 -DHAVE_UNISTD_H=1 -DHAVE_ALLOCA_H=1 -DHAVE_ENDIAN_H=1 -DLINUX
PAWN_INCLUDES := -I$(PAWN)/amx -I$(PAWN)/linux
COMPILE_AMX := $(PAWN_DEFS) $(PAWN_INCLUDES) -DAMX_NODYNALOAD -DAMX_NOPROPLIST -DENGINE_AMX_GUARD
AMX_OBJS := build/amx.o build/amxcore.o build/amxfloat.o
PAWNCC_NAMES := pawncc libpawnc lstring memfile sc1 sc2 sc3 sc4 sc5 sc6 sc7 sci18n sclist scmemfil scstate scvars hashtable/wrap_hashtable
PAWNCC_SRC := $(addprefix $(PAWN)/compiler/,$(addsuffix .c,$(PAWNCC_NAMES))) $(PAWN)/linux/binreloc.c
PAWN_HDR := $(wildcard $(PAWN)/compiler/*.h $(PAWN)/compiler/hashtable/*.h $(PAWN)/amx/*.h $(PAWN)/linux/*.h)
SOURCES := src/main.cpp src/config.cpp src/network.cpp src/world.cpp src/scene.cpp src/player_gameplay.cpp src/legacy_ui.cpp src/gameplay.cpp src/storage.cpp src/mysql.cpp src/entities.cpp src/streamer.cpp src/module.cpp src/timers.cpp src/scripting/lua_runtime.cpp src/scripting/pawn_runtime.cpp protocols/native.cpp protocols/legacy_query.cpp protocols/legacy_handshake.cpp protocols/legacy_reliability.cpp protocols/legacy_auth.cpp protocols/legacy_rpc.cpp
HEADERS := $(wildcard include/engine/*.hpp include/engine/*.h include/engine/scripting/*.hpp src/scripting/*.inc)
.PHONY: all test clean demo FORCE
all: build/engine-server build/sample-plugin.so build/pawncc demo
build/%.o: $(PAWN)/amx/%.c $(PAWN_HDR)
	mkdir -p build
	$(CC) $(CFLAGS) $(COMPILE_AMX) -c $< -o $@
build/engine-server: $(SOURCES) $(HEADERS) $(AMX_OBJS)
	mkdir -p build
	$(CXX) $(CXXFLAGS) $(PAWN_DEFS) $(PAWN_INCLUDES) -Iinclude $(SOURCES) $(AMX_OBJS) -pthread -ldl -lm -o $@
build/sample-plugin.so: plugins/sample.cpp include/engine/plugin.h
	mkdir -p build
	$(CXX) $(CXXFLAGS) -Iinclude -shared -fPIC $< -o $@
build/pawncc: $(PAWNCC_SRC) $(PAWN_HDR)
	mkdir -p build
	$(CC) $(CFLAGS) $(PAWN_DEFS) $(PAWN_INCLUDES) -DNO_MAIN -DENABLE_BINRELOC $(PAWNCC_SRC) -pthread -lm -o $@
demo: gamemodes/demo.amx gamemodes/compat_demo.amx gamemodes/nexus_demo.amx gamemodes/nlmp_scene_demo.amx
gamemodes/nlmp_scene_demo.amx: gamemodes/nlmp_scene_demo.pwn build/pawncc sdk/pawn/include/engine.inc
	./build/pawncc gamemodes/nlmp_scene_demo.pwn -isdk/pawn/include -ithird_party/pawn/include -psdk/pawn/include/engine_prefix.inc -d1 -O2 -ogamemodes/nlmp_scene_demo.amx
gamemodes/nexus_demo.amx: gamemodes/nexus_demo.pwn build/pawncc $(wildcard sdk/pawn/include/*.inc)
	./build/pawncc gamemodes/nexus_demo.pwn -isdk/pawn/include -ithird_party/pawn/include -psdk/pawn/include/engine_prefix.inc -d1 -O2 -ogamemodes/nexus_demo.amx
gamemodes/demo.amx: gamemodes/demo.pwn build/pawncc sdk/pawn/include/engine.inc sdk/pawn/include/engine_prefix.inc third_party/pawn/include/float.inc
	./build/pawncc gamemodes/demo.pwn -isdk/pawn/include -ithird_party/pawn/include -psdk/pawn/include/engine_prefix.inc -d1 -O2 -ogamemodes/demo.amx
gamemodes/compat_demo.amx: gamemodes/compat_demo.pwn build/pawncc sdk/pawn/include/engine.inc sdk/pawn/include/engine_compat.inc
	./build/pawncc gamemodes/compat_demo.pwn -isdk/pawn/include -ithird_party/pawn/include -psdk/pawn/include/engine_prefix.inc -d1 -O2 -ogamemodes/compat_demo.amx
build/entity-unit: tests/entity_unit.cpp src/entities.cpp src/streamer.cpp src/world.cpp src/player_gameplay.cpp src/legacy_ui.cpp src/gameplay.cpp src/storage.cpp $(HEADERS)
	mkdir -p build
	$(CXX) $(CXXFLAGS) -Iinclude tests/entity_unit.cpp src/entities.cpp src/streamer.cpp src/world.cpp src/player_gameplay.cpp src/legacy_ui.cpp src/gameplay.cpp src/storage.cpp -ldl -o $@
build/scene-cache-unit: tests/scene_cache_unit.cpp src/scene.cpp src/entities.cpp src/streamer.cpp src/world.cpp src/player_gameplay.cpp src/legacy_ui.cpp src/gameplay.cpp src/storage.cpp $(HEADERS)
	mkdir -p build
	$(CXX) $(CXXFLAGS) -Iinclude tests/scene_cache_unit.cpp src/scene.cpp src/entities.cpp src/streamer.cpp src/world.cpp src/player_gameplay.cpp src/legacy_ui.cpp src/gameplay.cpp src/storage.cpp -ldl -o $@
build/spatial-index-unit: tests/spatial_index_unit.cpp src/entities.cpp src/streamer.cpp src/world.cpp src/player_gameplay.cpp src/legacy_ui.cpp src/gameplay.cpp src/storage.cpp $(HEADERS)
	mkdir -p build
	$(CXX) $(CXXFLAGS) -Iinclude tests/spatial_index_unit.cpp src/entities.cpp src/streamer.cpp src/world.cpp src/player_gameplay.cpp src/legacy_ui.cpp src/gameplay.cpp src/storage.cpp -ldl -o $@
test: all build/entity-unit build/scene-cache-unit build/spatial-index-unit
	./build/entity-unit
	./build/scene-cache-unit
	./build/spatial-index-unit
	python3 tests/integration.py build/engine-server build/sample-plugin.so
	python3 tests/browser_integration.py build/engine-server
	python3 tests/legacy_handshake_integration.py build/engine-server
	python3 tests/legacy_auth_integration.py build/engine-server
	python3 tests/legacy_join_integration.py build/engine-server build/pawncc
	python3 tests/legacy_init_integration.py build/engine-server build/pawncc
	python3 tests/legacy_spawn_integration.py build/engine-server build/pawncc
	python3 tests/legacy_chat_integration.py build/engine-server build/pawncc
	python3 tests/render3d_unit.py
	python3 tests/nlmp_integration.py build/engine-server build/pawncc
	python3 tests/physics_integration.py build/engine-server build/pawncc
	python3 tests/lua_integration.py build/engine-server || test $$? -eq 77
	python3 tests/pawn_integration.py build/engine-server build/pawncc
	python3 tests/entity_integration.py build/engine-server build/pawncc
	python3 tests/gameplay_integration.py build/engine-server build/pawncc
	python3 tests/compat_integration.py build/engine-server build/pawncc
	python3 tests/bridge_integration.py build/engine-server build/pawncc
	python3 tests/nexus_integration.py build/engine-server build/pawncc
	python3 tests/mysql_integration.py build/engine-server build/pawncc || test $$? -eq 77
	python3 tests/reliable_integration.py build/engine-server build/pawncc
	python3 tests/scene_integration.py build/engine-server build/pawncc
	python3 tests/mobility_integration.py build/engine-server build/pawncc
	python3 tests/bridge_ui_integration.py build/engine-server build/pawncc
	python3 tests/amx_shift_integration.py build/engine-server build/pawncc
	python3 tests/snapshot_integration.py build/engine-server build/pawncc
	python3 tests/spatial_integration.py build/engine-server build/pawncc
clean:
	rm -rf build
