/*
 * bootshare.h - what the CAN bootloader (boot/boot.c), the application and tools/can_flash.py agree on.
 *
 * Flash layout (STM32F205RC, 256 KB; sectors 16/16/16/16/64/128 KB):
 *   0x08000000  sector 0     bootloader, 16 KB (only ever written over SWD)
 *   0x08004000  sectors 1-3  data: settings, controller profile, error log, odometer (see settings.c)
 *   0x08010000  sectors 4-5  application, 192 KB: vector table, header at +0x200, code, CRC-32 trailer
 *
 * The bootloader starts the application only when the header is valid and the CRC-32 (zlib) of
 * [APP_START, header.end) matches the word stored at header.end, so an interrupted update never runs.
 * It stays in the bootloader when the application asks for it (BOOT_REQ in RAM + reset), when L1 and L3
 * are held at power-on, when there is no valid application, or when the PC sends BL_INFO within
 * BOOT_LISTEN_MS of a reset (so a broken application can always be replaced over CAN).
 */
#ifndef BOOTSHARE_H
#define BOOTSHARE_H
#include <stdint.h>

#define BOOT_SIZE       0x4000u
#define APP_START       0x08010000u
#define APP_MAX         (192u * 1024u)
#define APP_HDR_OFF     0x200u                 /* after the 97-word vector table */
#define APP_MAGIC       0x50504149u            /* "IAPP" */

#define BOOT_REQ_ADDR   0x20017FF0u            /* above the stack (_estack), survives a reset */
#define BOOT_REQ_MAGIC  0xB0070AD5u
#define BOOT_REQ        (*(volatile uint32_t *)BOOT_REQ_ADDR)

typedef struct {
    uint32_t magic;          /* APP_MAGIC */
    uint32_t end;            /* address of the CRC-32 trailer = end of the image */
    char     ver[24];        /* firmware version, 0-terminated */
} app_header_t;
#define APP_HEADER ((const app_header_t *)(APP_START + APP_HDR_OFF))

/*
 * CAN link: Bafang layout, 29-bit IDs src[28:24] dst[23:19] op[18:16] cmd[15:0], 250 kbit/s.
 * The PC (BESST cable) is node 5, the display node 3. Commands are writes (op 0) from 5 to 3;
 * every answer is op 2 from 3 to 5 with the same cmd, data[0] = status.
 * The cmd range 0xB0xx/0xB1xx is not used by Bafang.
 *
 *   BL_ENTER  (app or bootloader) data "IONBOOT!": the application reboots into the bootloader
 *             (answers ST_OK first); the bootloader just answers.
 *   BL_INFO   -> st, boot version, app ok, 0, app max u32 (le)          (also: stay in the bootloader)
 *   BL_VER    -> st, then up to 7 characters of the app version per answer: data[0] of the request = offset
 *   BL_ERASE  data: length u32 -> erases the application sectors that hold [APP_START, +length).
 *             Takes up to ~4 s; answered when done.
 *   BL_BLOCK  data: offset u32 (multiple of 256) -> st. Starts a block; then 32 frames
 *             BL_DATA + i (i = 0..31), 8 bytes each, sent without answers.
 *   BL_COMMIT data: crc16 u16 (CRC-16/CCITT-FALSE over the 256 bytes) -> st, missing-frame mask u32.
 *             Programs the block when all 32 frames arrived and the CRC matches; the PC repeats the
 *             block on any error. A block already in flash with the same content is accepted again.
 *   BL_CHECK  -> st, app ok, 0, 0, crc32 u32
 *   BL_RUN    -> st, then starts the application (reset).
 */
#define BL_NODE_PC      5u
#define BL_NODE_DISP    3u
#define BL_CANID(src, dst, op, cmd) (((uint32_t)(src) << 24) | ((uint32_t)(dst) << 19) | ((uint32_t)(op) << 16) | (cmd))
enum {
    BL_ENTER  = 0xB000,
    BL_INFO   = 0xB001,
    BL_VER    = 0xB002,
    BL_ERASE  = 0xB003,
    BL_BLOCK  = 0xB004,
    BL_COMMIT = 0xB005,
    BL_CHECK  = 0xB006,
    BL_RUN    = 0xB007,
    BL_DATA   = 0xB100,     /* + frame index 0..31 */
};
#define BL_BLOCK_SIZE   256u
#define BL_ENTER_KEY    "IONBOOT!"
enum { ST_OK = 0, ST_BAD_CMD = 1, ST_BAD_ARG = 2, ST_FLASH = 3, ST_VERIFY = 4, ST_MISSING = 5, ST_CRC = 6 };
#define BOOT_VERSION    1u
#define BOOT_LISTEN_MS  150u

#endif
