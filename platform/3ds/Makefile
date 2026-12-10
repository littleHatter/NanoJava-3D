.DEFAULT_GOAL := all

ifndef DEVKITPRO
$(error Set DEVKITPRO to the devkitPro installation directory)
endif
DEVKITARM ?= $(DEVKITPRO)/devkitARM
CTRULIB ?= $(DEVKITPRO)/libctru
ARM_CC := $(DEVKITARM)/bin/arm-none-eabi-gcc
AMR_BUILD := $(abspath ../../build/3ds/opencore-amr-0.1.6)
AMR_LIB := $(AMR_BUILD)/amrnb/.libs/libopencore-amrnb.a
TOOLS := $(DEVKITPRO)/tools/bin
ROOT := ../..
BUILD := $(ROOT)/build/3ds
TARGET := $(BUILD)/NanoJava
CLASSLIB := $(ROOT)/build/m3g-classlib.jar
ARCH := -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft
CFLAGS := $(ARCH) -D__3DS__ -DNJ_M3G_PROFILE -DNJ_SOUNDFONT -DNJ_AMR_NB -std=gnu99 -O2 -g -Wall -Wextra \
          -Wno-unused-parameter -Wno-missing-field-initializers \
          -ffunction-sections -fdata-sections -MMD -MP -I$(CTRULIB)/include
SOURCES := $(wildcard $(ROOT)/src/vm/*.c $(ROOT)/src/util/*.c $(ROOT)/src/midp/*.c) \
           $(wildcard $(ROOT)/src/audio/*.c) $(wildcard *.c)
OBJECTS := $(addprefix $(BUILD)/,$(notdir $(SOURCES:.c=.o))) $(BUILD)/classlib.o $(BUILD)/keypad_assets.o $(BUILD)/m3g_shader.o
VPATH := $(sort $(dir $(SOURCES)))

.PHONY: all clean
all: $(TARGET).3dsx

$(BUILD):
	mkdir -p $@

$(BUILD)/%.o: %.c Makefile | $(BUILD)
	$(ARM_CC) $(CFLAGS) -c $< -o $@

$(BUILD)/m3g_shader.shbin: m3g_gpu.v.pica | $(BUILD)
	$(TOOLS)/picasso -o $@ $<

$(BUILD)/m3g_shader.o: $(BUILD)/m3g_shader.shbin
	printf "%s\n" ".section .rodata" ".balign 4" ".global m3g_shader_start, m3g_shader_end" "m3g_shader_start:" ".incbin \"$<\"" "m3g_shader_end:" | $(ARM_CC) $(ARCH) -x assembler -c -o $@ -

$(BUILD)/keypad_assets.S: assets/keypad.zip | $(BUILD)
	printf '%s\n' '.section .rodata' '.balign 4' '.global keypad_start, keypad_end' 'keypad_start:' '.incbin "$(abspath $<)"' 'keypad_end:' > $@

$(BUILD)/keypad_assets.o: $(BUILD)/keypad_assets.S
	$(ARM_CC) $(ARCH) -c $< -o $@

$(CLASSLIB): $(shell find $(ROOT)/classlib/src $(ROOT)/m3g-probe/src -name '*.java') $(ROOT)/Makefile $(ROOT)/m3g-probe/build.sh
	bash $(ROOT)/m3g-probe/build.sh

$(BUILD)/classlib.S: $(CLASSLIB) | $(BUILD)
	printf '%s\n' '.section .rodata' '.balign 4' '.global classlib_start, classlib_end' 'classlib_start:' '.incbin "$(abspath $<)"' 'classlib_end:' > $@

$(BUILD)/classlib.o: $(BUILD)/classlib.S
	$(ARM_CC) $(ARCH) -c $< -o $@

$(AMR_LIB): vendor/opencore-amr-0.1.6.tar.gz Makefile | $(BUILD)
	tar -xzf $< -C $(BUILD)
	cd $(AMR_BUILD) && ./configure --host=arm-none-eabi --disable-shared --enable-static \
	    --disable-amrnb-encoder CC="$(ARM_CC)" CXX="$(DEVKITARM)/bin/arm-none-eabi-g++" \
	    AR="$(DEVKITARM)/bin/arm-none-eabi-ar" RANLIB="$(DEVKITARM)/bin/arm-none-eabi-ranlib" \
	    CFLAGS="$(ARCH) -O2" CXXFLAGS="$(ARCH) -O2" LDFLAGS="$(ARCH) -specs=3dsx.specs -L$(CTRULIB)/lib" LIBS="-lctru"
	$(MAKE) -C $(AMR_BUILD)/amrnb

$(TARGET).elf: $(OBJECTS) $(AMR_LIB)
	$(ARM_CC) $(ARCH) -specs=3dsx.specs -Wl,--gc-sections -L$(CTRULIB)/lib -o $@ $^ -lcitro3d -lctru -lm

$(TARGET).smdh: assets/NanoJava3D.png Makefile | $(BUILD)
	$(TOOLS)/smdhtool --create "NanoJava 3D" "NanoJava 3D" "NanoJava contributors" $< $@

$(TARGET).3dsx: $(TARGET).elf $(TARGET).smdh
	$(TOOLS)/3dsxtool $< $@ --smdh=$(TARGET).smdh

clean:
	rm -rf $(BUILD)

-include $(OBJECTS:.o=.d)
