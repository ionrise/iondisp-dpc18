#ifndef BUTTONS_H
#define BUTTONS_H
#include <stdint.h>
#ifdef PLAT_RT
enum { BTN_POWER, BTN_UP, BTN_DOWN, BTN_LIGHT, BTN_INFO, BTN_COUNT };   /* the RT board's remote has 5 keys */
#else
enum { BTN_POWER, BTN_UP, BTN_DOWN, BTN_COUNT };
#endif
enum { EV_NONE = 0, EV_CLICK = 1, EV_LONG = 2 };
void buttons_scan(void);               /* call every 10 ms */
uint8_t buttons_event(int b);          /* returns and clears EV_* */
int  buttons_held(int b);              /* currently pressed (debounced) */
#endif
