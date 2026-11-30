#ifndef ADDISSOS_ATA_H
#define ADDISSOS_ATA_H
#include <stdint.h>

/* Primary-master ATA PIO, 28-bit LBA, read-only sector interface. */
int ata_init(void);
int ata_read_sector(uint32_t lba, void *buffer);

#endif
