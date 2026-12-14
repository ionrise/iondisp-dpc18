#!/bin/sh
# Build the DPC18 test firmware. Output: testfw.elf / testfw.bin (sector 0 only).
set -e
cd "$(dirname "$0")"
arm-none-eabi-gcc -mcpu=cortex-m3 -mthumb -Os -g -nostdlib -nostartfiles -ffreestanding -Wall -Wextra \
  -T link.ld -Wl,-Map=testfw.map -Wl,--gc-sections main.c ../../src/lcd.c -o testfw.elf
arm-none-eabi-objcopy -O binary testfw.elf testfw.bin
arm-none-eabi-size testfw.elf
arm-none-eabi-nm testfw.elf | grep -E " dbg$"
