/* SPDX-License-Identifier: Apache-2.0 */
/*
 * @file usb_download.h
 * @brief Feature report 0xD0: capability query and ROM download mode entry.
 */

#pragma once

#include <stdint.h>

#include "esp_err.h"

#define USB_DOWNLOAD_REPORT_ID    0xD0U
#define USB_DOWNLOAD_REPORT_SIZE  7U

/**
 * @brief Create the task that performs the switch to download mode.
 * @return ESP_OK on success, ESP_ERR_NO_MEM otherwise.
 */
esp_err_t usb_download_init(void);

/**
 * @brief Fill the GET_REPORT reply: "BDY!", version, capabilities, 0.
 * @param  buffer: output buffer.
 * @param  length: buffer size.
 * @return number of bytes written, 0 if the buffer is too small.
 */
uint16_t usb_download_get_feature(uint8_t *buffer, uint16_t length);

/**
 * @brief Handle SET_REPORT; a valid "BDY!" 0x01 0x01 request schedules download mode.
 * @param  buffer: report payload without the report ID.
 * @param  length: payload size.
 */
void usb_download_set_feature(const uint8_t *buffer, uint16_t length);

/**
 * @brief Restart into ROM download mode (USB-Serial-JTAG, 303A:1001). Does not return.
 */
void usb_download_restart(void);
