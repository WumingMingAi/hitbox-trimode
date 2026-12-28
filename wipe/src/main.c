/* SPDX-License-Identifier: MIT */
/* Factory-reset firmware. Erases the 0xe8000..0xec000 settings carve-out —
   the pad's hitbox_nvs + bt_settings partitions and the receiver's single
   16 KiB hitbox_nvs — then reboots into the UF2 bootloader (GPREGRET=0x57,
   the same magic the pad's ENTER_UF2 chord uses). The bootloader drive
   appearing on the PC is the completion signal; drag the normal firmware
   in next. The erase is idempotent, so an interrupted flow simply repeats. */
#include <zephyr/kernel.h>
#include <zephyr/storage/flash_map.h>
#include <zephyr/drivers/entropy.h>
#include <hal/nrf_gpio.h>

int main(void)
{
    const struct flash_area *area;
    int rc = flash_area_open(FIXED_PARTITION_ID(wipe_area), &area);
    if (!rc) {
        rc = flash_area_erase(area, 0, area->fa_size);
        flash_area_close(area);
    }
    /* Reboot into the bootloader even if the erase failed, so the normal
       firmware can always be flashed back; a failed erase just keeps the
       old settings. */
    NRF_POWER->GPREGRET = 0x57;
    __DSB();
    NVIC_SystemReset();
    return rc;
}
