#---------------------------------------------------------------------------------
# Splinter Cell Conviction (Android 3.2.2) -- Nintendo Switch wrapper
# (32-bit/AArch32, android32/dcr32).
#
# Ships NO game code and NO game assets: the player's own APK supplies
# libschp.so and their own extracted data supplies
# gameloft/games/SCHP/. Build with ./build.sh (MSYS2 + devkitARM).
#---------------------------------------------------------------------------------
TARGET               := SplinterCellConviction_nx
PORT_NPDM_PROGRAM_ID := 0x01000000000010D6
PORT_NPDM_VERSION    := 0.0.1
# The engine is a 2011 Irrlicht fork with recursive scene loaders and a
# streaming audio thread; the sibling ports of the same family need 12 MB.
PORT_NPDM_MAIN_STACK := 0xC00000

# The engine loads its packs (ZIPs) and its Ogg sounds with many small reads.
PORT_CFLAGS += -DRT_STDIO_READ_BUF=65536

# Mesa's GLES 1.1 front end: this engine is fixed-function only (it imports
# glMatrixMode/glOrthox/glColorPointer and no shader entry point at all), so
# GLES1 is the whole renderer, not just the menu path.
PORT_LIBS = -Wl,--whole-archive $(PORTLIBS)/lib/libGLESv1_CM.a -Wl,--no-whole-archive
# Mesa 20 ships GLES1 and GLES2 as separate archives that both define the
# common dispatch entry points; the first definition (GLES1) is the one the
# fixed-function path needs, the second supplies the ES2-only names.
PORT_LDFLAGS += -Wl,--allow-multiple-definition

include runtime/runtime.mk

# The ExeFS `main` is a 32-bit NSO. devkitPro's elf2nso takes AArch64 only, so
# the port converts its own ELF32: three LZ4 segments, the format elf2nso.c
# writes.
$(BUILD)/$(TARGET).nso: $(TARGET).elf | $(BUILD)
	@echo $(TARGET).nso
	@python3 tools/elf2nso32.py $< $@
