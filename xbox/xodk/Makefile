# Invoke from the repository root after preparing the recompilation sources.
XODK_TITLE := Snowboard Kids 2
XODK_TITLE_ID := 534B3202
XODK_BUILD_DIR := build-xbox/xodk-game
XODK_SOURCE ?= build-xbox/xodk-source
GEN := build-xbox/generated
RDP := build-xbox/rdp
AUDIO := build-xbox/parallel-n64/mupen64plus-rsp-hle/src
XODK_MIXER := build-xbox/xodk-audio/alist.c
XODK_SOURCES := xbox/xodk/local_code/cache.c xbox/xodk/local_code/translate.c xbox/runtime.c xbox/profile.c xbox/graphics.c xbox/audio_task.c xbox/xodk/pcm.c xbox/xodk/widescreen.c \
    $(wildcard $(GEN)/funcs_*.c) $(GEN)/missing.c $(wildcard $(GEN)/xbox_mods.c) $(RDP)/n64video.c $(wildcard $(RDP)/rdp_emit*.c) \
    $(XODK_MIXER) $(addprefix $(AUDIO)/,alist_audio.c audio.c resample_hq.c hle_memory.c)
XODK_CFLAGS_EXTRA := -std=gnu2x -DNDEBUG -Ixbox -Ixbox/xodk/include -I$(GEN) -I$(RDP) -I$(AUDIO) \
    -Ilib/N64ModernRuntime/librecomp/include -fms-extensions \
    -idirafter $(XODK_SOURCE)/src/runtime/win32/include -idirafter $(XODK_SOURCE)/src
XODK_SDL_OPENGL := no
include $(XODK_DIR)/xodk.mk
XODK_LINKFLAGS += -map:$(BUILD)/game.map
# Patch a build-local copy of the pinned mixer. Publish the source only once
# git has successfully applied the patch, including on incremental builds.
$(abspath $(XODK_MIXER)): $(AUDIO)/alist.c xbox/xodk/patches/audio1-gain.patch
	@mkdir -p "$(@D)"
	@set -e; stage=$$(mktemp -d build-xbox/mixer.XXXXXX); \
	    trap 'rm -f "$$stage/alist.c"; rmdir "$$stage"' EXIT; \
	    cp "$<" "$$stage/alist.c"; \
	    git apply --no-index --directory="$$stage" xbox/xodk/patches/audio1-gain.patch; \
	    mv "$$stage/alist.c" "$@"
$(XBOX_DIR)/snowboardkids2.z64: build-xbox/bin/snowboardkids2.z64
	@mkdir -p $(@D)
	cp $< $@
$(XBOX_DIR)/nv2a.on:
	@mkdir -p $(@D)
	touch $@
all $(ISO): $(XBOX_DIR)/snowboardkids2.z64 $(XBOX_DIR)/nv2a.on


# Keep the renderer dependencies usable with Windows-hosted clang as well.
$(call xodk_objects,$(RDP)/n64video.c): $(wildcard xbox/gpu_*.h xbox/xodk/*.h)
$(call xodk_objects,$(RDP)/rdp_emit_frontend.c): xbox/xodk/fixed_matrix.h xbox/xodk/clipped_motion.h
$(call xodk_objects,xbox/runtime.c): xbox/spectator_input.h xbox/launcher/session.h xbox/launcher/cartridge.h $(GEN)/recomp.h $(wildcard $(GEN)/xbox_mods.h)

$(call xodk_objects,xbox/graphics.c) $(call xodk_objects,$(RDP)/n64video.c): xbox/launcher/session.h

.PHONY: local-game
local-game: $(XBOX_DIR)/default.xbe
	cp "$<" "$(OUTPUT)/game.xbe"

$(call xodk_objects,xbox/xodk/local_code/cache.c): $(GEN)/recomp.h xbox/launcher/cartridge.h xbox/xodk/local_code/translate.h
