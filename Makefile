# Build: make            (needs arm-none-eabi-gcc in PATH)
#   build/dpc18.bin        application with CRC trailer: update over CAN with the BESST cable (tools/can_flash.py)
#   build/dpc18_full.bin   bootloader + application: first install over SWD (make swd)
#   build/hello.bin        smallest test application for the bootloader (make hello)
TARGET  = dpc18
FW_VER := $(shell git describe --always --dirty 2>/dev/null || echo dev)
CC      = arm-none-eabi-gcc
OBJCOPY = arm-none-eabi-objcopy
SIZE    = arm-none-eabi-size
CFLAGS  = -mcpu=cortex-m3 -mthumb -Os -g -Wall -Wextra -std=gnu11 \
          -ffunction-sections -fdata-sections -Isrc -Iprotocol -DFW_VER=\"$(FW_VER)\" $(EXTRA_CFLAGS)
LDFLAGS = -mcpu=cortex-m3 -mthumb -T dpc18.ld -nostartfiles \
          -Wl,--gc-sections -specs=nano.specs -specs=nosys.specs
SRC     = $(wildcard src/*.c)
OBJ     = $(SRC:src/%.c=build/%.o) build/ionproto.o

BOOT_SRC = boot/boot.c src/startup.c src/board.c src/lcd.c src/system.c src/can.c
BOOT_OBJ = $(BOOT_SRC:%.c=build/boot/%.o)
BOOT_LDFLAGS = $(subst dpc18.ld,boot/boot.ld,$(LDFLAGS))

HELLO_SRC = tools/hello/main.c src/startup.c src/board.c src/lcd.c src/system.c src/can.c src/candisp.c
HELLO_OBJ = $(HELLO_SRC:%.c=build/hello/%.o)

all: build/$(TARGET).bin build/$(TARGET)_full.bin

build/%.o: src/%.c src/*.h protocol/ionproto.h | build
	$(CC) $(CFLAGS) -c $< -o $@
build/ionproto.o: protocol/ionproto.c protocol/ionproto.h | build
	$(CC) $(CFLAGS) -c $< -o $@
build/$(TARGET).elf: $(OBJ) dpc18.ld
	$(CC) $(LDFLAGS) $(OBJ) -o $@
	$(SIZE) $@
build/$(TARGET).bin: build/$(TARGET).elf tools/mkimage.py
	$(OBJCOPY) -O binary $< build/$(TARGET).raw
	python tools/mkimage.py app build/$(TARGET).raw $@

build/boot/%.o: %.c src/*.h | build
	mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@
build/boot.elf: $(BOOT_OBJ) boot/boot.ld
	$(CC) $(BOOT_LDFLAGS) $(BOOT_OBJ) -o $@
	$(SIZE) $@
build/boot.bin: build/boot.elf
	$(OBJCOPY) -O binary $< $@
build/$(TARGET)_full.bin: build/boot.bin build/$(TARGET).bin
	python tools/mkimage.py full build/boot.bin build/$(TARGET).bin $@

build/hello/%.o: %.c src/*.h | build
	mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@
build/hello.elf: $(HELLO_OBJ) dpc18.ld
	$(CC) $(LDFLAGS) $(HELLO_OBJ) -o $@
	$(SIZE) $@
build/hello.bin: build/hello.elf tools/mkimage.py
	$(OBJCOPY) -O binary $< build/hello.raw
	python tools/mkimage.py app build/hello.raw $@
hello: build/hello.bin build/boot.bin
	python tools/mkimage.py full build/boot.bin build/hello.bin build/hello_full.bin
build:
	mkdir -p build

# first install over SWD (ST-Link, OpenOCD): bootloader + application, sectors 0 and 4-5 (data sectors 1-3 kept)
swd: build/boot.bin build/$(TARGET).bin
	openocd -f tools/openocd-stm32f2-stlink.cfg -c "init; reset halt; flash write_image erase build/boot.bin 0x08000000; \
	  flash write_image erase build/$(TARGET).bin 0x08010000; verify_image build/boot.bin 0x08000000; reset run; shutdown"
# update over CAN with the BESST cable (close BESST first)
can: build/$(TARGET).bin
	python tools/can_flash.py build/$(TARGET).bin

clean:
	rm -rf build
.PHONY: all hello swd can clean

# ---- second DPC18 board (NXP i.MX RT106x, behind Bafang's own updater): make rt ----
#   build/rt/DPC18_iondisp_rt.bin   load with BESST like a Bafang display file (tools/mkbafang.py)
RT_CFLAGS  = -DPLAT_RT=1 -mcpu=cortex-m7 -mthumb -mfloat-abi=soft -Os -g -Wall -Wextra -std=gnu11 \
             -ffunction-sections -fdata-sections -I- -Irt -Isrc -Iprotocol -DFW_VER=\"$(FW_VER)\" $(EXTRA_CFLAGS)
RT_LDFLAGS = -mcpu=cortex-m7 -mthumb -mfloat-abi=soft -T rt/rt.ld -nostartfiles \
             -Wl,--gc-sections -specs=nano.specs -specs=nosys.specs
RT_SHARED  = main ui menu ride lang font ring errlog ionlink ion_desc candisp ionlink_port bafangctl
RT_SRC     = $(RT_SHARED:%=src/%.c) $(wildcard rt/*.c) protocol/ionproto.c
RT_OBJ     = $(RT_SRC:%.c=build/rt/%.o)

build/rt/%.o: %.c rt/*.h src/*.h protocol/ionproto.h
	mkdir -p $(dir $@)
	$(CC) $(RT_CFLAGS) -c $< -o $@
build/rt/dpc18rt.elf: $(RT_OBJ) rt/rt.ld
	$(CC) $(RT_LDFLAGS) $(RT_OBJ) -o $@
	$(SIZE) $@
build/rt/DPC18_iondisp_rt.bin: build/rt/dpc18rt.elf tools/mkbafang.py
	$(OBJCOPY) -O binary $< build/rt/dpc18rt.raw
	python tools/mkbafang.py build/rt/dpc18rt.raw $@
rt: build/rt/DPC18_iondisp_rt.bin
.PHONY: rt

# ---- screens rendered on the PC (real ui.c / menu.c / fonts) -> build/ui_*.png ----
# needs a host C compiler: zig (winget install zig.zig) or gcc
HOSTCC  ?= zig cc
UISIM_SRC = sim/uisim.c src/ui.c src/menu.c src/font.c src/ring.c src/lang.c src/ride.c src/ion_desc.c
uisim: | build
	$(HOSTCC) -O1 -w -DUISIM -Iprotocol -Isrc $(UISIM_SRC) -o build/uisim.exe
	./build/uisim.exe
	python tools/ppm2png.py build
.PHONY: uisim
