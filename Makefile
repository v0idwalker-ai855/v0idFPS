# v0idFPS. Makes v0idFPS_v<version>.elf, the version comes from src/main.h.
# Needs https://github.com/ps5-payload-dev/sdk, with the crt folder of
# 27 December 2026 or later: v0.50 does not know 14.23, 14.40 and 14.42.
#   PS5_PAYLOAD_SDK=/opt/ps5-payload-sdk make     -> v0idFPS_v<version>.elf
#   make check                                    -> tests, on a Linux PC
SRC := src/main.c src/watch.c src/unity.c src/icall.c src/unreal.c src/clock.c src/update.c src/titles.c src/assets.c src/notices.c
FLAGS := -O2 -Wall -Wextra -Wno-format-truncation -Isrc
OUT := v0idFPS_v$(shell sed -n 's/^.define VERSION "\(.*\)"/\1/p' src/main.h).elf
all: $(OUT)
ifneq ($(PS5_PAYLOAD_SDK),)
include $(PS5_PAYLOAD_SDK)/toolchain/prospero.mk
endif
$(OUT): $(SRC) src/plat_ps5.c $(wildcard src/*.h)
	$(CC) $(FLAGS) -o $@ $(SRC) src/plat_ps5.c
	@python3 tests/firmware.py $@ $(PS5_PAYLOAD_SDK)/bin/llvm-objdump 2>/dev/null || python3 tests/firmware.py $@ $(shell command -v llvm-objdump-18 llvm-objdump | head -1) || { rm -f $@; exit 1; }
src/notices.c: src/assets.c
src/assets.c: src/lang.txt tools/lang.py src/ui.html src/icon0.png tools/embed.py
	python3 tools/embed.py $@ ui_html=src/ui.html icon_png=src/icon0.png
# needs LLVM 18 with AMDGPU; the result is in the repository
gpu:
	python3 gpu/build.py
# what the update button of the app reads, to be sent to the repository with a release
update: $(OUT)
	python3 tools/update.py $(OUT)
check: src/assets.c
	python3 tests/run.py
clean:
	rm -f $(OUT) src/assets.c src/notices.c
.PHONY: all update check clean gpu
