# ROM-independent Xbox launcher. Invoke from the project root with XODK_DIR and XODK_SOURCE set.
XODK_TITLE := Snowboard Kids 2 Setup
XODK_TITLE_ID := 534B32A1
XODK_BUILD_DIR := build-xbox/launcher
XODK_SOURCE ?= build-xbox/xodk-source
XODK_SOURCES := xbox/launcher/main.c
XODK_CFLAGS_EXTRA := -Ixbox/xodk/include -fms-extensions -idirafter $(XODK_SOURCE)/src/runtime/win32/include -idirafter $(XODK_SOURCE)/src
include $(XODK_DIR)/xodk.mk
XODK_LINKFLAGS += -map:$(BUILD)/launcher.map


$(call xodk_objects,xbox/launcher/main.c): xbox/launcher/cartridge.h xbox/launcher/session.h

# Package one known build output even if the staging directory holds private files.
.PHONY: launcher-zip
launcher-zip: $(XBOX_DIR)/default.xbe
	python -m zipfile -c "$(OUTPUT)/launcher.tmp" "$<"
	mv "$(OUTPUT)/launcher.tmp" "$(OUTPUT)/sk2-launcher.zip"
