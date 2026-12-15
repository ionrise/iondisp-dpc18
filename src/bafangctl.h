/*
 * bafangctl.h - Bafang CAN controller protocol, display side (stock M-series controllers).
 * Frame layout from the open DPC245 firmware (github.com/glodnickim/evistdrive-hmi-dpc245v3, src/bafang_can.c)
 * and bafang_canable_pro (github.com/mdi-9/bafang_canable_pro); see docs/BAFANG_CAN.md. Not yet tried with a
 * Bafang controller.
 */
#ifndef BAFANGCTL_H
#define BAFANGCTL_H
#include <stdint.h>
#include "can.h"
#include "ionlink.h"

int  bafang_frame(const can_frame_t *f);            /* 1 = a Bafang controller/battery frame (always parsed) */
void bafang_poll(uint32_t now, uint8_t assist, uint8_t levels, uint8_t light, uint8_t walk, uint8_t auto_off_min);
int  bafang_seen(void);                             /* a Bafang controller has spoken since power on */
int  bafang_comm_ok(void);                          /* its speed/current frame within the last 1.5 s */
const ion_telem_t *bafang_telem(void);              /* same fields as IONRISE; unknown ones marked unknown */
uint8_t bafang_soc(void);                           /* controller's battery %, 255 = unknown */
#endif
