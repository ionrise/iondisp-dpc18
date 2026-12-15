/* can.h - bxCAN1 on PA11 (RX) / PA12 (TX), 250 kbit/s, 29-bit IDs, all frames accepted. */
#ifndef CAN_H
#define CAN_H
#include <stdint.h>

typedef struct { uint32_t id; uint8_t len, ext; uint8_t data[8]; } can_frame_t;

/* irq = 1: received frames go to a 32-frame ring from the RX0 interrupt (application);
 * irq = 0: can_recv() reads the hardware FIFO directly (bootloader). */
void can_init(uint32_t pclk1_hz, int irq);
int  can_send(uint32_t id, const void *data, uint8_t len);      /* 0 = all 3 mailboxes busy */
int  can_recv(can_frame_t *f);                                  /* 1 = got a frame */
int  can_tx_idle(void);                                         /* all mailboxes empty */
extern volatile uint32_t g_can_rx, g_can_tx, g_can_drop;

/* Bafang layout of the 29-bit ID */
#define CANID(src, dst, op, cmd) (((uint32_t)(src) << 24) | ((uint32_t)(dst) << 19) | ((uint32_t)(op) << 16) | (cmd))
#define CANID_SRC(id) (((id) >> 24) & 0x1Fu)
#define CANID_DST(id) (((id) >> 19) & 0x1Fu)
#define CANID_OP(id)  (((id) >> 16) & 7u)
#define CANID_CMD(id) ((id) & 0xFFFFu)
enum { N_SENSOR = 1, N_CTRL = 2, N_DISP = 3, N_BATT = 4, N_BESST = 5 };
enum { OP_WRITE = 0, OP_READ = 1, OP_RESP = 2, OP_ERR = 3, OP_LSTART = 4, OP_LCONT = 5, OP_LEND = 6 };

#endif
