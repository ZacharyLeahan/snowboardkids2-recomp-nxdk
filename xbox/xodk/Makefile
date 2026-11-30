# Invoke from the repository root after preparing the recompilation sources.
XODK_TITLE := Snowboard Kids 2
XODK_TITLE_ID := 534B3202
XODK_BUILD_DIR := build-xbox/xodk-game
XODK_SOURCE ?= build-xbox/xodk-source
GEN := build-xbox/generated
RDP := build-xbox/rdp
AUDIO := build-xbox/parallel-n64/mupen64plus-rsp-hle/src
XODK_SOURCES := xbox/runtime.c xbox/profile.c xbox/graphics.c xbox/audio_task.c xbox/xodk/pcm.c \
    $(wildcard $(GEN)/funcs_*.c) $(GEN)/missing.c $(wildcard $(GEN)/xbox_mods.c) $(RDP)/n64video.c $(wildcard $(RDP)/rdp_emit*.c) \
    $(addprefix $(AUDIO)/,alist_audio.c alist.c audio.c resample_hq.c hle_memory.c)
XODK_CFLAGS_EXTRA := -std=gnu2x -DNDEBUG -Ixbox -Ixbox/xodk/include -I$(GEN) -I$(RDP) -I$(AUDIO) \
    -Ilib/N64ModernRuntime/librecomp/include -fms-extensions \
    -idirafter $(XODK_SOURCE)/src/runtime/win32/include -idirafter $(XODK_SOURCE)/src
XODK_SDL_OPENGL := no
include $(XODK_DIR)/xodk.mk
XODK_LINKFLAGS += -map:$(BUILD)/game.map
$(XBOX_DIR)/snowboardkids2.z64: build-xbox/bin/snowboardkids2.z64
	@mkdir -p $(@D)
	cp $< $@
$(XBOX_DIR)/nv2a.on:
	@mkdir -p $(@D)
	touch $@
all $(ISO): $(XBOX_DIR)/snowboardkids2.z64 $(XBOX_DIR)/nv2a.on


# Keep the renderer dependencies usable with Windows-hosted clang as well.
$(call xodk_objects,$(RDP)/n64video.c): $(wildcard xbox/gpu_*.h xbox/xodk/*.h)
$(call xodk_objects,xbox/runtime.c): $(GEN)/recomp.h $(wildcard $(GEN)/xbox_mods.h)
