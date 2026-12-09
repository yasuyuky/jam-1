CC ?= cc
PYTHON ?= python3
WASM_CC ?= clang
CORE = src/parts.c src/lead.c src/harmony.c src/jam.c src/audio.c src/file.c
PLATFORM = .build/platform
PLATFORM_READY = $(PLATFORM)/.host-ready
CFLAGS = -std=c11 -O2 -Wall -Wextra -ffp-contract=off
WASM_EXPORTS = jam_init jam_mix_seed jam_knob jam_global_value jam_global_edit jam_edit_mask jam_toggle_scale_note jam_generate jam_chord_info jam_sounding_key jam_harmony_pending jam_phrase_slot jam_played_chord jam_part_value jam_kit_custom jam_part_knob jam_page_control jam_control_name jam_control_choice jam_control_min jam_part_max jam_drum_generate jam_drum_step jam_drum_mask jam_pitch_step jam_lead_generate jam_lead_view jam_lead_ending_bars jam_lead_enabled jam_lead_toggle action status file_ptr audio_ptr snapshot restore render set_name rename_set saved

.PHONY: web serve firmware host test demo site serve-site
web: build/web/jam.wasm
	cp web/*.css web/*.mjs build/web/
	$(PYTHON) tools/build_site.py web

$(PLATFORM_READY): tools/build_fm1.py fm1/*.inc fm1/platform.patch src/*.h
	$(PYTHON) tools/build_fm1.py host
	touch $@

build/web/jam.wasm: $(CORE) src/jam.h web/engine.c web/panel.c $(PLATFORM_READY)
	mkdir -p build/web
	$(WASM_CC) --target=wasm32 -nostdlib -ffreestanding -fno-builtin $(CFLAGS) -Wno-unused-function \
		-Isrc -I$(PLATFORM)/firmware/src -I$(PLATFORM)/build/gen \
		-Wl,--no-entry -Wl,--export-memory $(addprefix -Wl$(comma)--export=,$(WASM_EXPORTS)) \
		$(CORE) web/engine.c web/panel.c -o $@

comma := ,
WASM_EXPORTS += jam_learn_begin jam_learn_cancel jam_learn_count jam_learn_key jam_learn_finish
WASM_EXPORTS += panel_init panel_input panel_turn panel_frame panel_screen panel_title panel_message panel_button_leds panel_key_leds panel_take_save panel_save_failed
serve: web
	$(PYTHON) -m http.server 8765 --bind 127.0.0.1 --directory build/web
firmware build/jam-1.fwsc: src/*.c src/*.h fm1/* tools/build_fm1.py
	$(PYTHON) tools/build_fm1.py firmware
host: build/jam-host
build/jam-host: $(CORE) src/wire.c src/*.h tools/host.c $(PLATFORM_READY)
	mkdir -p build
	$(CC) $(CFLAGS) -DJAM_TRACE -Wno-unused-function -Wno-unused-variable -Isrc -I.build/platform/host \
		-I.build/platform/firmware/src -I.build/platform/build/gen tools/host.c $(CORE) src/wire.c -lm -o $@
test: host web
	build/jam-host --test
	node --test tests/*.mjs
demo: host web
	mkdir -p build/demo
	build/jam-host --demo build/demo
	node tools/export-midi.mjs build/demo/evening-jam.jam1 build/demo/evening-jam.mid

site: demo
	# Both native builds prepare the same platform tree. Finish the host build first.
	$(MAKE) build/jam-1.fwsc
	$(PYTHON) tools/build_site.py
	$(PYTHON) tests/site.py build/site

serve-site: site
	$(PYTHON) -m http.server 8766 --bind 127.0.0.1 --directory build/site
