/* SPDX-License-Identifier: Apache-2.0 */
/*
 * @file boot_guard.c
 * @brief Crash counter kept in RTC memory across resets.
 */

#include "boot_guard.h"

#include <stdbool.h>
#include <stdint.h>

#include "esp_attr.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "hal/usb_serial_jtag_ll.h"
#include "soc/rtc_cntl_reg.h"
#include "soc/soc.h"

#define BOOT_GUARD_MAGIC 0xB0D6A2D5UL

static const char *tag = "boot_guard";

/* Survive software, panic and watchdog resets; random after power-on, hence the magic. */
static RTC_NOINIT_ATTR uint32_t s_magic;
static RTC_NOINIT_ATTR uint32_t s_crashes;
static esp_timer_handle_t s_timer;

static bool is_crash(esp_reset_reason_t reason)
{
    return reason == ESP_RST_PANIC || reason == ESP_RST_INT_WDT ||
           reason == ESP_RST_TASK_WDT || reason == ESP_RST_WDT;
}

/**
 * @brief The app ran long enough: forget earlier crashes.
 */
static void boot_guard_healthy(void *arg)
{
    (void)arg;
    s_crashes = 0U;
}

void boot_guard_check(void)
{
    const esp_reset_reason_t reason = esp_reset_reason();
    if (s_magic != BOOT_GUARD_MAGIC || !is_crash(reason))
    {
        s_magic = BOOT_GUARD_MAGIC;
        s_crashes = 0U;
    }
    else
    {
        s_crashes++;
        ESP_LOGW(tag, "crash reset %lu of %u", (unsigned long)s_crashes, BOOT_GUARD_CRASH_LIMIT);
    }

    if (s_crashes >= BOOT_GUARD_CRASH_LIMIT)
    {
        s_crashes = 0U;
        ESP_LOGE(tag, "repeated crashes: entering ROM download mode");
        usb_serial_jtag_ll_phy_enable_external(false);
        REG_WRITE(RTC_CNTL_OPTION1_REG, RTC_CNTL_FORCE_DOWNLOAD_BOOT);
        esp_restart();
    }

    const esp_timer_create_args_t args =
    {
        .callback = boot_guard_healthy,
        .name = "boot_guard",
    };
    if (esp_timer_create(&args, &s_timer) == ESP_OK)
    {
        (void)esp_timer_start_once(s_timer, (uint64_t)BOOT_GUARD_HEALTHY_MS * 1000ULL);
    }
}
