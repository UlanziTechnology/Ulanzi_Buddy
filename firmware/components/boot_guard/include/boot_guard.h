/* SPDX-License-Identifier: Apache-2.0 */
/*
 * @file boot_guard.h
 * @brief Enter ROM download mode after repeated crashes, so a broken app can be reflashed over USB.
 *
 * A crash is a reset caused by a panic or a watchdog. If BOOT_GUARD_CRASH_LIMIT crashes happen in a
 * row, each within BOOT_GUARD_HEALTHY_MS of boot, the next boot goes straight to ROM download mode
 * (USB-Serial-JTAG, 303A:1001) instead of starting the app.
 */

#pragma once

#ifdef __cplusplus
extern "C"
{
#endif

#define BOOT_GUARD_CRASH_LIMIT 3U
#define BOOT_GUARD_HEALTHY_MS  10000U

/**
 * @brief Count this boot and enter download mode if the limit is reached. Call first in app_main().
 */
void boot_guard_check(void);

#ifdef __cplusplus
}
#endif
