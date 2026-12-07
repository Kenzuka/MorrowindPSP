TARGET = MorrowindPSP
.DEFAULT_GOAL := EBOOT.PBP
OBJS = src/platform/psp/main.o src/platform/psp/input_psp.o src/platform/psp/openmw/log_stub.o src/components/input/bindings.o src/components/ui/font.o src/components/ui/title_layout.o src/components/render/depth_sort.o src/components/render/asset_path.o src/platform/psp/room_demo.o src/components/render/clip.o src/components/render/land_normals.o src/components/esm3/reader.o src/components/esm3/ref1.o src/components/esm3/openmw_reader.o src/components/physics/collision_grid.o src/components/physics/navigation.o src/components/physics/pathgrid.o src/components/physics/ray_pick.o src/components/dialogue/dlg1.o src/components/dialogue/select.o src/components/items/itm1.o src/components/items/cnt1.o src/components/items/inventory.o src/components/items/container_cache.o src/components/items/use.o src/components/items/armor.o src/components/player/ply1.o src/components/player/stats.o src/components/player/fall_damage.o src/components/combat/combat.o src/components/crime/crime.o src/components/save/sav1.o src/components/script/mws1.o src/components/script/vm.o src/components/world/clock.o
OBJS += src/components/actors/actor_refs.o
OBJS += src/components/input/settings.o
OBJS += src/components/save/slots.o
OBJS += src/components/perf/frame_stats.o
OBJS += src/components/magic/spell.o src/components/magic/effects.o src/components/magic/active.o
OBJS += src/components/ui/cell_name.o src/components/ui/hud_boxes.o

OPENMW_SOURCE ?= Resources/openmw
OPENMW_REQUIRED_REVISION = 2f7c6c034e7de7e652cb287db5704a5c0b7e874a
OPENMW_ACTUAL_REVISION = $(shell git -C "$(OPENMW_SOURCE)" rev-parse HEAD 2>/dev/null)
ifneq ($(strip $(MAKECMDGOALS)),clean)
ifneq ($(OPENMW_ACTUAL_REVISION),$(OPENMW_REQUIRED_REVISION))
$(error OpenMW source at OPENMW_SOURCE=$(OPENMW_SOURCE) must be revision $(OPENMW_REQUIRED_REVISION))
endif
endif

OPENMW_NIF_NAMES = base controller data effect extra niffile nifstream node \
	particle physics property texture
OPENMW_NIF_OBJECTS = $(addprefix build/openmw/nif_,$(addsuffix .o,$(OPENMW_NIF_NAMES)))
OPENMW_OBJECTS = build/openmw/esmreader.o build/openmw/loadtes3.o \
	build/openmw/loadcell.o build/openmw/loadpgrd.o build/openmw/loadland.o \
	build/openmw/loadstat.o build/openmw/loadacti.o build/openmw/loaddoor.o build/openmw/loadcont.o build/openmw/loadligh.o \
	build/openmw/loadappa.o build/openmw/loadarmo.o build/openmw/loadclot.o \
	build/openmw/loadlock.o build/openmw/loadmisc.o build/openmw/loadprob.o \
	build/openmw/loadrepa.o build/openmw/loadweap.o build/openmw/loadalch.o \
	build/openmw/loadbook.o build/openmw/loadingr.o \
	build/openmw/loadmgef.o build/openmw/loadskil.o \
	build/openmw/loadcrea.o build/openmw/loadrace.o build/openmw/loadbsgn.o build/openmw/aipackage.o \
	build/openmw/loadspel.o build/openmw/loadench.o \
	build/openmw/spelllist.o build/openmw/transport.o \
	build/openmw/effectlist.o build/openmw/attr.o \
	build/openmw/loadltex.o build/openmw/cellref.o build/openmw/toutf8.o \
	build/openmw/refid.o build/openmw/stringrefid.o \
	build/openmw/esm3exteriorcellrefid.o build/openmw/formid.o \
	build/openmw/generatedrefid.o build/openmw/indexrefid.o \
	$(OPENMW_NIF_OBJECTS) build/openmw/nif_runtime.o \
	build/openmw/files_hash.o build/openmw/murmurhash3.o
OBJS += $(OPENMW_OBJECTS)
EXTRA_CLEAN += $(OPENMW_OBJECTS)

EXTRA_CLEAN += $(OPENMW_NIF_OBJECTS)
EXTRA_CLEAN += build/openmw/nif_runtime.o build/openmw/files_hash.o \
	build/openmw/murmurhash3.o

.PHONY: openmw-nif-objects
openmw-nif-objects: $(OPENMW_NIF_OBJECTS)

PSP_CONFIG ?= $(shell command -v psp-config 2>/dev/null)
ifeq ($(strip $(PSP_CONFIG)),)
PSP_CONFIG := $(firstword $(wildcard /opt/pspdev/bin/psp-config))
endif
ifneq ($(strip $(PSP_CONFIG)),)
PSPDEV ?= $(patsubst %/bin/psp-config,%,$(PSP_CONFIG))
PSPSDK ?= $(PSPDEV)/psp/sdk
export PATH := $(dir $(PSP_CONFIG)):$(PATH)
export PSPDEV PSPSDK
endif

INCDIR = src
CFLAGS = -O2 -G0 -Wall -Wextra
CXXFLAGS += -std=c++20 -ffunction-sections -fdata-sections \
	-Isrc/platform/psp/openmw/esm_compat \
	-I$(OPENMW_SOURCE) -I$(OPENMW_SOURCE)/components \
	-I$(OPENMW_SOURCE)/build \
	-include src/platform/psp/openmw/compat.hpp
LDFLAGS += -Wl,--gc-sections \
	-Wl,--undefined=mw_openmw_esm3_read_pathgrid \
	-Wl,--undefined=mw_openmw_nif_open_file
LIBS += -lstdc++
ASFLAGS = $(CFLAGS)

BUILD_PRX = 1
PSP_FW_VERSION = 660
LIBS = -lpspdebug -lpspdisplay -lpspctrl -lpsppower -lpspgu -lpspgum -lm

EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = Morrowind PSP

include $(PSPSDK)/lib/build.mak

LINK.c = $(CXX) $(CXXFLAGS) $(LDFLAGS)

build/openmw/esmreader.o: $(OPENMW_SOURCE)/components/esm3/esmreader.cpp
	mkdir -p build/openmw
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/openmw/loadtes3.o: $(OPENMW_SOURCE)/components/esm3/loadtes3.cpp
	mkdir -p build/openmw
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/openmw/loadcell.o: $(OPENMW_SOURCE)/components/esm3/loadcell.cpp
	mkdir -p build/openmw
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/openmw/loadpgrd.o: $(OPENMW_SOURCE)/components/esm3/loadpgrd.cpp
	mkdir -p build/openmw
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/openmw/loadland.o: $(OPENMW_SOURCE)/components/esm3/loadland.cpp
	mkdir -p build/openmw
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/openmw/loadltex.o: $(OPENMW_SOURCE)/components/esm3/loadltex.cpp
	mkdir -p build/openmw
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/openmw/loadstat.o: $(OPENMW_SOURCE)/components/esm3/loadstat.cpp
	mkdir -p build/openmw
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/openmw/loadacti.o: $(OPENMW_SOURCE)/components/esm3/loadacti.cpp
	mkdir -p build/openmw
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/openmw/loaddoor.o: $(OPENMW_SOURCE)/components/esm3/loaddoor.cpp
	mkdir -p build/openmw
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/openmw/loadcont.o: $(OPENMW_SOURCE)/components/esm3/loadcont.cpp
	mkdir -p build/openmw
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/openmw/loadligh.o: $(OPENMW_SOURCE)/components/esm3/loadligh.cpp
	mkdir -p build/openmw
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/openmw/loadalch.o: $(OPENMW_SOURCE)/components/esm3/loadalch.cpp
	mkdir -p build/openmw
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/openmw/loadappa.o: $(OPENMW_SOURCE)/components/esm3/loadappa.cpp
	mkdir -p build/openmw
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/openmw/loadarmo.o: $(OPENMW_SOURCE)/components/esm3/loadarmo.cpp
	mkdir -p build/openmw
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/openmw/loadclot.o: $(OPENMW_SOURCE)/components/esm3/loadclot.cpp
	mkdir -p build/openmw
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/openmw/loadbook.o: $(OPENMW_SOURCE)/components/esm3/loadbook.cpp
	mkdir -p build/openmw
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/openmw/loadingr.o: $(OPENMW_SOURCE)/components/esm3/loadingr.cpp
	mkdir -p build/openmw
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/openmw/loadlock.o: $(OPENMW_SOURCE)/components/esm3/loadlock.cpp
	mkdir -p build/openmw
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/openmw/loadmisc.o: $(OPENMW_SOURCE)/components/esm3/loadmisc.cpp
	mkdir -p build/openmw
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/openmw/loadprob.o: $(OPENMW_SOURCE)/components/esm3/loadprob.cpp
	mkdir -p build/openmw
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/openmw/loadrepa.o: $(OPENMW_SOURCE)/components/esm3/loadrepa.cpp
	mkdir -p build/openmw
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/openmw/loadweap.o: $(OPENMW_SOURCE)/components/esm3/loadweap.cpp
	mkdir -p build/openmw
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/openmw/loadmgef.o: $(OPENMW_SOURCE)/components/esm3/loadmgef.cpp
	mkdir -p build/openmw
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/openmw/loadskil.o: $(OPENMW_SOURCE)/components/esm3/loadskil.cpp
	mkdir -p build/openmw
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/openmw/loadcrea.o: $(OPENMW_SOURCE)/components/esm3/loadcrea.cpp
	mkdir -p build/openmw
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/openmw/aipackage.o: $(OPENMW_SOURCE)/components/esm3/aipackage.cpp
	mkdir -p build/openmw
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/openmw/loadrace.o: $(OPENMW_SOURCE)/components/esm3/loadrace.cpp
	mkdir -p build/openmw
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/openmw/loadbsgn.o: $(OPENMW_SOURCE)/components/esm3/loadbsgn.cpp
	mkdir -p build/openmw
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/openmw/loadspel.o: $(OPENMW_SOURCE)/components/esm3/loadspel.cpp
	mkdir -p build/openmw
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/openmw/loadench.o: $(OPENMW_SOURCE)/components/esm3/loadench.cpp
	mkdir -p build/openmw
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/openmw/spelllist.o: $(OPENMW_SOURCE)/components/esm3/spelllist.cpp
	mkdir -p build/openmw
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/openmw/transport.o: $(OPENMW_SOURCE)/components/esm3/transport.cpp
	mkdir -p build/openmw
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/openmw/effectlist.o: $(OPENMW_SOURCE)/components/esm3/effectlist.cpp
	mkdir -p build/openmw
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/openmw/attr.o: $(OPENMW_SOURCE)/components/esm/attr.cpp
	mkdir -p build/openmw
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/openmw/cellref.o: $(OPENMW_SOURCE)/components/esm3/cellref.cpp
	mkdir -p build/openmw
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/openmw/toutf8.o: $(OPENMW_SOURCE)/components/toutf8/toutf8.cpp
	mkdir -p build/openmw
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/openmw/refid.o: $(OPENMW_SOURCE)/components/esm/refid.cpp
	mkdir -p build/openmw
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/openmw/stringrefid.o: $(OPENMW_SOURCE)/components/esm/stringrefid.cpp
	mkdir -p build/openmw
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/openmw/esm3exteriorcellrefid.o: $(OPENMW_SOURCE)/components/esm/esm3exteriorcellrefid.cpp
	mkdir -p build/openmw
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/openmw/formid.o: $(OPENMW_SOURCE)/components/esm/formid.cpp
	mkdir -p build/openmw
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/openmw/generatedrefid.o: $(OPENMW_SOURCE)/components/esm/generatedrefid.cpp
	mkdir -p build/openmw
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/openmw/indexrefid.o: $(OPENMW_SOURCE)/components/esm/indexrefid.cpp
	mkdir -p build/openmw
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/openmw/nif_%.o: $(OPENMW_SOURCE)/components/nif/%.cpp
	mkdir -p build/openmw
	$(CXX) -Isrc/platform/psp/openmw/nif_compat $(CXXFLAGS) -c $< -o $@

build/openmw/nif_runtime.o: src/components/render/openmw_nif.cpp
	mkdir -p build/openmw
	$(CXX) -Isrc/platform/psp/openmw/nif_compat $(CXXFLAGS) -c $< -o $@

build/openmw/files_hash.o: $(OPENMW_SOURCE)/components/files/hash.cpp
	mkdir -p build/openmw
	$(CXX) -I$(OPENMW_SOURCE)/extern/smhasher/include $(CXXFLAGS) -c $< -o $@

build/openmw/murmurhash3.o: $(OPENMW_SOURCE)/extern/smhasher/MurmurHash3.cpp
	mkdir -p build/openmw
	$(CXX) -I$(OPENMW_SOURCE)/extern/smhasher \
		-I$(OPENMW_SOURCE)/extern/smhasher/include/smhasher \
		-I$(OPENMW_SOURCE)/extern/smhasher/include $(CXXFLAGS) -c $< -o $@
