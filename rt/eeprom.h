/* eeprom.h - the board's 24C04 (512 bytes) on LPI2C3. Bafang keeps its settings and the updater's boot flag here. */
#ifndef EEPROM_H
#define EEPROM_H
#include <stdint.h>

/* Bytes Bafang uses: 0x000 boot flag (0 = stay in the updater), 0x001-0x08D settings, 0x0B5-0x15F a table.
 * iondisp keeps its own data at EE_OWN and above, so Bafang's settings survive a trip to iondisp and back. */
#define EE_BOOTFLAG 0x000u
#define EE_OWN      0x180u
#define EE_SIZE     0x200u

void eeprom_init(void);
int  eeprom_read(uint16_t addr, void *dst, unsigned len);          /* 0 = ok */
int  eeprom_write(uint16_t addr, const void *src, unsigned len);   /* 0 = ok; skips bytes that already match */
#endif
