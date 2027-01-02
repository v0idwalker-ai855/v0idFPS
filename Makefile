# v0idFPS. Makes v0idFPS_v<version>.elf, the version comes from src/main.h.
# Needs https://github.com/ps5-payload-dev/sdk, with the crt folder of
# 27 December 2026 or later: v0.50 does not know 14.23, 14.40 and 14.42.
#   PS5_PAYLOAD_SDK=/opt/ps5-payload-sdk make     -> v0idFPS_v<version>.elf
#   make check                                    -> tests, on a Linux PC
SRC := src/main.c src/watch.c src/unity.c src/icall.c src/unreal.c src/clock.c src/update.c src/bar.c src/patch.c src/titles.c src/fg5.c src/room.c src/frostbite.c src/forms.c src/sixty.c src/named.c src/tempo.c src/boot.c src/vrr.c src/sum.c src/hz.c src/safe.c src/assets.c src/notices.c
FLAGS := -O2 -Wall -Wextra -Wno-format-truncation -Isrc -Ibar/include
OUT := v0idFPS_v$(shell sed -n 's/^.define VERSION "\(.*\)"/\1/p' src/main.h | head -1).elf
# the whole program once more inside, for the list of what Payload Manager starts
SELF := -DSELF='"self.tmp"'
ifneq ($(LAB),)
SELF :=
FLAGS += -DLAB
OUT := v0idFPS_LAB.elf
endif
all: $(OUT)
ifneq ($(PS5_PAYLOAD_SDK),)
include $(PS5_PAYLOAD_SDK)/toolchain/prospero.mk
endif
$(OUT): $(SRC) src/plat_ps5.c src/kmods.c $(wildcard src/*.h)
	$(CC) $(FLAGS) -o self.tmp $(SRC) src/plat_ps5.c src/kmods.c -lSceSystemService -lSceUserService
	$(CC) $(FLAGS) $(SELF) -o $@ $(SRC) src/plat_ps5.c src/kmods.c -lSceSystemService -lSceUserService
	@rm -f self.tmp
	@python3 tests/firmware.py $@ $(PS5_PAYLOAD_SDK)/bin/llvm-objdump 2>/dev/null || python3 tests/firmware.py $@ $(shell command -v llvm-objdump-18 llvm-objdump | head -1) || { rm -f $@; exit 1; }
src/notices.c: src/assets.c
src/assets.c: src/lang.txt tools/lang.py src/ui.html src/icon0.png tools/embed.py bar/bar.elf
	python3 tools/embed.py $@ ui_html=src/ui.html icon_png=src/icon0.png bar_elf=bar/bar.elf
# needs LLVM 18 with AMDGPU; the result is in the repository
gpu:
	python3 gpu/build.py
	python3 gpu/hz.py
# what draws the counter on top of a game; the result is in the repository
bar:
	sh bar/build.sh
# what the update button of the app reads, to be sent to the repository with a release
update: $(OUT)
	python3 tools/update.py $(OUT)
check: src/assets.c
	cc -g -Wall -Wextra -fsanitize=address,undefined -o /tmp/vf_kmods tests/kmods.c src/kmods.c && /tmp/vf_kmods
	cc -g -Wall -Wextra -fsanitize=address,undefined -o /tmp/vf_pace tests/pace.c src/hz.c && /tmp/vf_pace
	python3 tests/run.py
	python3 tests/fg5_test.py
clean:
	rm -f $(OUT) src/assets.c src/notices.c
.PHONY: all update check clean gpu bar
