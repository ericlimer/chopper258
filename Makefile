$(shell mkdir -p bin/game bin/base bin/exe)

all: bin/chopper258
	
clean:
	rm -rf bin

UNAME := $(shell uname -s)

ifeq ($(UNAME),Darwin)
	IFLAGS := -I . $(shell sdl2-config --cflags)
	CFLAGS := -Wno-format -fsanitize=float-divide-by-zero -g -flto -DNDEBUG -fno-strict-aliasing -std=gnu99 $(IFLAGS)
	LDFLAGS := $(shell sdl2-config --libs)
else
	IFLAGS := -I . -I /usr/include/SDL2
	CFLAGS := -rdynamic -g -flto -DNDEBUG -fno-strict-aliasing -O1 -std=gnu99 $(IFLAGS)
	LDFLAGS := -lSDL2 -lpthread -lm
endif
	
bin/%.c.o: %.c Makefile
	gcc $(CFLAGS) -c $< -o $@

bin/base/font.c.o: base/font.c base/font.h base/fontdata.h base/shared.h
bin/base/render.c.o: base/render.c include/base/render_proto.h base/render.h base/shared.h base/sdl.h 
bin/base/sound.c.o: base/sound.c include/base/sound_proto.h base/sound.h base/sdl.h base/shared.h base/regressor.h
bin/base/input.c.o: base/input.c include/base/input_proto.h base/input.h base/sdl.h base/shared.h base/render.h
bin/base/turbo.c.o: base/turbo.c include/base/turbo_proto.h base/shared.h base/turbo.h base/font.h base/harness.h
bin/base/harness.c.o: base/harness.c base/harness.h base/shared.h
bin/base/textbox.c.o: base/textbox.c base/textbox.h base/turbo.h base/font.h
bin/base/json.c.o: base/json.c base/json.h base/jsmn.h
bin/game/map.c.o: game/map.c game/map.h base/json.h base/turbo.h base/font.h base/harness.h
bin/game/terrain_model.c.o: game/terrain_model.c game/terrain_model.h game/map.h base/turbo.h base/shared.h
bin/game/terrain_model_dump.c.o: game/terrain_model_dump.c game/terrain_model.h game/map.h
bin/game/entity.c.o: game/entity.c game/entity.h
bin/game/entity_def.c.o: game/entity_def.c game/entity_def.h base/json.h base/harness.h
bin/game/mission.c.o: game/mission.c game/mission.h base/json.h base/harness.h
bin/game/campaign.c.o: game/campaign.c game/campaign.h game/crater.h base/json.h
bin/game/vehicle.c.o: game/vehicle.c game/vehicle.h
bin/game/campaign_rules.c.o: game/campaign_rules.c game/campaign_rules.h game/campaign.h game/crater.h base/json.h
bin/base/sound_arbiter.c.o: base/sound_arbiter.c base/sound_arbiter.h base/turbo.h
bin/game/procgen.c.o: game/procgen.c game/procgen.h base/json.h
bin/game/chopper2.c.o: game/chopper2.c base/turbo.h game/mouse.h game/vehicles.h \
	 game/people.h game/bombs.h game/building.h game/explode.h \
	 game/missiona.h game/title.h game/map.h game/terrain_dump.h game/missions.h \
	 game/harness_state.h base/harness.h base/textbox.h base/font.h game/terrain_model.h \
	 game/entity.h game/entity_def.h game/entity_game.h game/entity_selftest.h game/world_selftest.h base/sound_arbiter.h \
	 game/mission.h game/mission_game.h game/mission_selftest.h tests/legacy/missions_legacy.h \
	 game/campaign.h game/campaign_game.h game/vehicle.h game/campaign_rules.h game/campaign_hub.h \
	 game/crater.h game/campaign_world.h game/procgen.h game/campaign_endless.h game/procgen_selftest.h
bin/exe/chopper258.c.o: exe/chopper258.c base/shared.h base/sdl.h base/harness.h base/turbo.h game/map.h game/terrain_model.h \
	game/entity.h game/entity_def.h game/mission.h game/campaign.h game/campaign_rules.h game/procgen.h \
	base/input.h base/sound.h base/render.h

bin/chopper258: bin/exe/chopper258.c.o \
	            bin/base/input.c.o \
	            bin/base/sound.c.o \
	            bin/base/render.c.o \
		        bin/game/chopper2.c.o \
			    bin/base/turbo.c.o \
			    bin/base/harness.c.o \
			    bin/base/textbox.c.o \
			    bin/base/json.c.o \
			    bin/game/map.c.o \
			    bin/game/terrain_model.c.o \
			    bin/game/terrain_model_dump.c.o \
			    bin/game/entity.c.o \
			    bin/game/entity_def.c.o \
			    bin/game/mission.c.o \
			    bin/game/campaign.c.o \
			    bin/game/vehicle.c.o \
			    bin/game/campaign_rules.c.o \
			    bin/game/procgen.c.o \
			    bin/base/sound_arbiter.c.o \
				bin/base/font.c.o
	gcc $(CFLAGS) $^ -o $@ $(LDFLAGS)

# ---------------------------------------------------------------------------
# Phase 0 replay harness targets.
#
#   make test   -- build, then replay every tests/golden/*.rec headless and
#                  diff both digest channels. Non-zero on any divergence.
#   make asan   -- build a sanitizer variant WITHOUT -DNDEBUG (F-7) and run the
#                  same golden suite under AddressSanitizer + UBSan.
# ---------------------------------------------------------------------------
.PHONY: all clean test asan record promote test-text

SRCS := exe/chopper258.c base/input.c base/sound.c base/render.c \
        game/chopper2.c base/turbo.c base/harness.c base/textbox.c base/font.c \
        base/json.c game/map.c game/terrain_model.c game/terrain_model_dump.c \
        game/entity.c game/entity_def.c game/mission.c game/campaign.c game/vehicle.c game/campaign_rules.c game/procgen.c base/sound_arbiter.c

ASAN_BIN   := bin/chopper258-asan
ASAN_FLAGS := -Wno-format -g -O1 -fno-strict-aliasing -std=gnu99 \
              -fno-omit-frame-pointer -fsanitize=address,undefined \
              -fno-sanitize-recover=undefined

test: all
	@BIN=./bin/chopper258 bash tests/run.sh
	@BIN=./bin/chopper258 bash tests/selfcheck.sh
	@BIN=./bin/chopper258 bash tests/sessions.sh
	@BIN=./bin/chopper258 bash tests/terrain.sh
	@BIN=./bin/chopper258 bash tests/entities.sh
	@BIN=./bin/chopper258 bash tests/world.sh
	@BIN=./bin/chopper258 bash tests/missions.sh
	@BIN=./bin/chopper258 bash tests/campaign.sh
	@BIN=./bin/chopper258 bash tests/procgen.sh
	@BIN=./bin/chopper258 bash tests/pilots.sh

# Most of the game is headers #included into chopper2.c, so the one-shot ASan
# build must depend on them too or header edits replay a stale binary (#17).
ASAN_HDRS := $(wildcard base/*.h game/*.h include/base/*.h tests/legacy/*.h)

$(ASAN_BIN): $(SRCS) $(ASAN_HDRS) Makefile
	gcc $(ASAN_FLAGS) $(IFLAGS) $(SRCS) -o $(ASAN_BIN) $(LDFLAGS)

asan: $(ASAN_BIN)
	@BIN=$(ASAN_BIN) bash tests/run.sh
	@BIN=$(ASAN_BIN) bash tests/sessions.sh
	@BIN=$(ASAN_BIN) bash tests/terrain.sh
	@BIN=$(ASAN_BIN) bash tests/entities.sh
	@BIN=$(ASAN_BIN) bash tests/world.sh
	@BIN=$(ASAN_BIN) bash tests/missions.sh
	@BIN=$(ASAN_BIN) bash tests/campaign.sh
	@BIN=$(ASAN_BIN) bash tests/procgen.sh
	@BIN=$(ASAN_BIN) bash tests/pilots.sh

# Record a golden by playing the game. Usage:
#   make record REC=tests/golden/mission1.rec
# Play the mission to its end, then quit with Q/Esc; the .rec and .digest are
# written on exit. See tests/README.md.
record: all
	@test -n "$(REC)" || { echo "usage: make record REC=tests/golden/<name>.rec [SEED=n]"; exit 2; }
	@./bin/chopper258 --record "$(REC)" $(if $(SEED),--seed $(SEED),) || true

# Turn a kept play session into a golden, if it replays green. Usage:
#   make promote                            list the latest sessions
#   make promote S=last NAME=mission12      (S= a listed name, a path, or last)
promote: all
	@BIN=./bin/chopper258 bash tests/promote.sh "$(S)" "$(NAME)"

# Unit-test the text layout engine against the real font data, headless (no SDL).
test-text:
	gcc -DNDEBUG -Wno-format -std=gnu99 -I . base/textbox.c base/font.c tests/text_selftest.c -o bin/text_selftest
	./bin/text_selftest
