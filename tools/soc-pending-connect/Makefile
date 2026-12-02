# Build with devkitARM and libctru (devkitPro 3ds-dev).
ifeq ($(strip $(DEVKITARM)),)
$(error DEVKITARM must be set)
endif
ifeq ($(strip $(DEVKITPRO)),)
$(error DEVKITPRO must be set)
endif
CC := $(DEVKITARM)/bin/arm-none-eabi-gcc
ARCH := -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft
CTRULIB ?= $(DEVKITPRO)/libctru
.PHONY: all clean
all: soc-pending-connect.3dsx
soc-pending-connect.elf: main.c
	$(CC) $(ARCH) -D__3DS__ -O2 -Wall -mword-relocations -ffunction-sections -I$(CTRULIB)/include -specs=3dsx.specs $< -L$(CTRULIB)/lib -lctru -lm -o $@
soc-pending-connect.3dsx: soc-pending-connect.elf
	$(DEVKITPRO)/tools/bin/3dsxtool $< $@
clean:
	rm -f soc-pending-connect.elf soc-pending-connect.3dsx
