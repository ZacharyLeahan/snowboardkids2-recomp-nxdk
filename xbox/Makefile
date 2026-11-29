NXDK_SDL = y
XBE_TITLE = Snowboard Kids 2
NXDK_DIR ?= $(abspath ../../nxdk)
NXDK_LDFLAGS += -map:../build-xbox/game.map
BUILD := $(abspath ../build-xbox)
GEN := $(BUILD)/generated
OUTPUT_DIR := $(BUILD)/bin
GEN_XISO := ../build-xbox/snowboardkids2.iso
GAME := $(wildcard $(GEN)/funcs_*.c)
ifeq ($(GAME),)
$(error Run xbox/prepare.py first)
endif
SRCS := $(CURDIR)/profile.c $(CURDIR)/pcm.c $(CURDIR)/runtime.c $(GAME) $(GEN)/missing.c
NXDK_CFLAGS += -O2 -DNDEBUG -std=gnu2x -I$(GEN) -I$(CURDIR) -I$(abspath ../lib/N64ModernRuntime/librecomp/include)
RDP := $(BUILD)/rdp
SRCS += $(CURDIR)/graphics.c $(RDP)/n64video.c $(wildcard $(RDP)/rdp_emit*.c)
NXDK_CFLAGS += -I$(RDP) -I$(NXDK_DIR)/lib/zlib
AUDIO := $(BUILD)/parallel-n64/mupen64plus-rsp-hle/src
SRCS += $(CURDIR)/audio_task.c $(addprefix $(AUDIO)/,alist_audio.c alist.c audio.c resample_hq.c hle_memory.c)
$(CURDIR)/audio_task.obj: NXDK_CFLAGS += -I$(AUDIO)
PBGL_DIR := $(BUILD)/pbgl
NXDK_CFLAGS += -I$(PBGL_DIR)/include
include $(NXDK_DIR)/Makefile
include $(PBGL_DIR)/config_pbgl.make
main.exe: $(PBGL_LIB)
$(GAME:.c=.obj) $(CURDIR)/runtime.obj $(GEN)/missing.obj: $(GEN)/recomp.h $(CURDIR)/multiply.h

$(GEN_XISO): $(OUTPUT_DIR)/snowboardkids2.z64
$(RDP)/n64video.obj: $(CURDIR)/gpu_rdp.h $(CURDIR)/gpu_combiner.h $(CURDIR)/gpu_stream.h $(CURDIR)/gpu_vertices.h
$(RDP)/rdp_emit_frontend.obj: $(CURDIR)/gpu_vertices.h
