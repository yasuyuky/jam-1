PYTHON ?= python3
WASM_CC ?= clang
CORE = src/jam.c src/audio.c src/file.c
CFLAGS = -std=c11 -O2 -Wall -Wextra -ffp-contract=off
WASM_EXPORTS = jam_init jam_mix_seed jam_knob action status file_ptr audio_ptr snapshot restore render set_name rename_set saved

.PHONY: web serve firmware
web: build/web/jam.wasm
	cp web/*.html web/*.css web/*.mjs build/web/

build/web/jam.wasm: $(CORE) src/jam.h web/engine.c web/memory.c
	mkdir -p build/web
	$(WASM_CC) --target=wasm32 -nostdlib -ffreestanding -fno-builtin $(CFLAGS) -Isrc \
		-Wl,--no-entry -Wl,--export-memory $(addprefix -Wl$(comma)--export=,$(WASM_EXPORTS)) \
		$(CORE) web/engine.c web/memory.c -o $@

comma := ,
serve: web
	$(PYTHON) -m http.server 8765 --bind 127.0.0.1 --directory build/web
firmware:
	$(PYTHON) tools/build_fm1.py firmware
