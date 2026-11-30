#include "ata.h"
#include "ports.h"

#define ATA_DATA       0x1F0
#define ATA_ERROR      0x1F1
#define ATA_SECCOUNT   0x1F2
#define ATA_LBA0       0x1F3
#define ATA_LBA1       0x1F4
#define ATA_LBA2       0x1F5
#define ATA_DRIVE      0x1F6
#define ATA_STATUS     0x1F7
#define ATA_COMMAND    0x1F7
#define ATA_ALTSTATUS  0x3F6

#define ATA_SR_ERR  0x01
#define ATA_SR_DRQ  0x08
#define ATA_SR_DF   0x20
#define ATA_SR_BSY  0x80

#define ATA_CMD_READ 0x20
#define ATA_TIMEOUT 1000000u

static int wait_not_busy(void)
{
    for (uint32_t i = 0; i < ATA_TIMEOUT; ++i) {
        uint8_t status = inb(ATA_STATUS);
        if (status == 0xFF) return 0;
        if (!(status & ATA_SR_BSY))
            return !(status & (ATA_SR_ERR | ATA_SR_DF));
    }
    return 0;
}

static void io_delay(void)
{
    (void)inb(ATA_ALTSTATUS);
    (void)inb(ATA_ALTSTATUS);
    (void)inb(ATA_ALTSTATUS);
    (void)inb(ATA_ALTSTATUS);
}

int ata_init(void)
{
    outb(ATA_DRIVE, 0xA0); /* primary channel, master, CHS identify selection */
    io_delay();
    return wait_not_busy();
}

int ata_read_sector(uint32_t lba, void *buffer)
{
    if (!buffer || lba > 0x0FFFFFFFu)
        return 0;

    if (!wait_not_busy())
        return 0;

    outb(ATA_DRIVE, (uint8_t)(0xE0u | ((lba >> 24) & 0x0Fu)));
    io_delay();
    outb(ATA_SECCOUNT, 1);
    outb(ATA_LBA0, (uint8_t)lba);
    outb(ATA_LBA1, (uint8_t)(lba >> 8));
    outb(ATA_LBA2, (uint8_t)(lba >> 16));
    outb(ATA_COMMAND, ATA_CMD_READ);

    for (uint32_t i = 0; i < ATA_TIMEOUT; ++i) {
        uint8_t status = inb(ATA_STATUS);
        if (status == 0xFF || (status & (ATA_SR_ERR | ATA_SR_DF)))
            return 0;
        if (!(status & ATA_SR_BSY) && (status & ATA_SR_DRQ)) {
            uint16_t *words = (uint16_t *)buffer;
            for (uint32_t w = 0; w < 256; ++w) {
                uint16_t value;
                __asm__ volatile ("inw %1, %0" : "=a"(value) : "Nd"((uint16_t)ATA_DATA));
                words[w] = value;
            }
            io_delay();
            return 1;
        }
    }
    return 0;
}
