/* SPDX-License-Identifier: Apache-2.0 */
/*
 * @file usb_hid_port.h
 * @brief Text byte stream over a vendor USB HID interface (TinyUSB, 303A:4004 "Buddy Open").
 *
 * Report 0x01 (Input and Output, 63 bytes) carries [len 0-62][data]: the data of consecutive
 * reports forms one byte stream, split into lines by the command protocol. Feature report
 * 0xD0 queries capabilities and enters ROM download mode (see docs/protocol.md).
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C"
{
#endif

/**
 * @brief Receive callback, called from the HID receive task.
 * @param  data: received bytes.
 * @param  length: number of bytes.
 * @param  context: context given at registration.
 */
typedef void (*usb_hid_port_rx_cb_t)(const uint8_t *data,
                                     size_t length,
                                     void *context);

/**
 * @brief Install TinyUSB with the Buddy HID interface and start the receive/transmit tasks.
 * @param  rx_cb: receive callback, must not be NULL.
 * @param  context: receive callback context.
 * @return ESP_OK on success, otherwise invalid argument, already initialized or out of resources.
 */
esp_err_t usb_hid_port_init(usb_hid_port_rx_cb_t rx_cb, void *context);

/**
 * @brief Send bytes; concurrent callers never interleave within one call.
 *
 * Data is queued as input reports. If the host is not connected or does not read, data is
 * dropped after a short timeout, so callers never block for long.
 *
 * @param  data: bytes to send.
 * @param  length: number of bytes.
 * @return ESP_OK if all queued, ESP_ERR_TIMEOUT if some was dropped,
 *         ESP_ERR_INVALID_STATE if the host is not connected or not initialized.
 */
esp_err_t usb_hid_port_write(const uint8_t *data, size_t length);

/**
 * @brief Whether the device is configured by a USB host.
 * @return true if connected.
 */
bool usb_hid_port_is_connected(void);

#ifdef __cplusplus
}
#endif
