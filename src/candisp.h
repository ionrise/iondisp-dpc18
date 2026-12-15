/* candisp.h - the display's own side of the CAN bus: identity registers, reboot into the bootloader. */
#ifndef CANDISP_H
#define CANDISP_H
#include <stdint.h>
#include "can.h"

/* call for every received frame; returns 1 when the frame was for the display service (and handled) */
int  candisp_frame(const can_frame_t *f);
void candisp_poll(uint32_t now);       /* long replies without acknowledge carry on after 100 ms */
extern volatile uint8_t g_boot_req;    /* set when the PC asked for the bootloader (BL_ENTER) */

#endif
