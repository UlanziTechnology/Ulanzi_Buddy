/* SPDX-License-Identifier: Apache-2.0 */
/*
 * @file usb_download.c
 * @brief Feature report 0xD0: capability query and ROM download mode entry.
 *
 * GET returns "BDY!", protocol version 0x01, capabilities (bit0 download mode, bit1 Buddy text
 * protocol) and 0. SET "BDY!" 0x01 0x01 detaches USB, hands the internal PHY back to
 * USB-Serial-JTAG and restarts into ROM download mode, which appears as 303A:1001.
 */

#include "usb_download.h"

#include <stdbool.h>
#include <string.h>

#include "esp_log.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "hal/usb_serial_jtag_ll.h"
#include "soc/rtc_cntl_reg.h"
#include "soc/soc.h"
#include "tusb.h"

#define USB_DOWNLOAD_TASK_STACK_SIZE   2048U
#define USB_DOWNLOAD_TASK_PRIORITY     2U
/* Let the SET_REPORT status stage finish before the host sees the device leave. */
#define USB_DOWNLOAD_ACK_DELAY_MS      100U
#define USB_DOWNLOAD_DETACH_DELAY_MS   50U
#define USB_DOWNLOAD_PROTOCOL_VERSION  0x01U
#define USB_DOWNLOAD_CAP_DOWNLOAD      0x01U
#define USB_DOWNLOAD_CAP_TEXT_PROTOCOL 0x02U
#define USB_DOWNLOAD_CMD_ENTER         0x01U

static const char *tag = "usb_download";
static const uint8_t s_magic[4] = {'B', 'D', 'Y', '!'};
static TaskHandle_t s_task;
static volatile bool s_requested;

void usb_download_restart(void)
{
    /* The internal FS PHY goes back to USB-Serial-JTAG, so ROM download shows up as 303A:1001. */
    usb_serial_jtag_ll_phy_enable_external(false);
    REG_WRITE(RTC_CNTL_OPTION1_REG, RTC_CNTL_FORCE_DOWNLOAD_BOOT);
    esp_restart();
}

/**
 * @brief Wait for a request, detach USB and restart into download mode.
 * @param  arg: task argument, unused.
 */
static void usb_download_task(void *arg)
{
    (void)arg;
    (void)ulTaskNotifyTake(pdTRUE, portMAX_DELAY);

    ESP_LOGI(tag, "entering ROM download mode");
    vTaskDelay(pdMS_TO_TICKS(USB_DOWNLOAD_ACK_DELAY_MS));
    (void)tud_disconnect();
    vTaskDelay(pdMS_TO_TICKS(USB_DOWNLOAD_DETACH_DELAY_MS));
    usb_download_restart();
}

esp_err_t usb_download_init(void)
{
    s_requested = false;
    if (xTaskCreate(usb_download_task,
                    "usb_download",
                    USB_DOWNLOAD_TASK_STACK_SIZE,
                    NULL,
                    USB_DOWNLOAD_TASK_PRIORITY,
                    &s_task) != pdPASS)
    {
        s_task = NULL;
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

uint16_t usb_download_get_feature(uint8_t *buffer, uint16_t length)
{
    if (buffer == NULL || length < USB_DOWNLOAD_REPORT_SIZE)
    {
        return 0U;
    }
    memset(buffer, 0, USB_DOWNLOAD_REPORT_SIZE);
    memcpy(buffer, s_magic, sizeof(s_magic));
    buffer[4] = USB_DOWNLOAD_PROTOCOL_VERSION;
    buffer[5] = USB_DOWNLOAD_CAP_DOWNLOAD | USB_DOWNLOAD_CAP_TEXT_PROTOCOL;
    return USB_DOWNLOAD_REPORT_SIZE;
}

void usb_download_set_feature(const uint8_t *buffer, uint16_t length)
{
    if (buffer == NULL || length < 6U ||
        memcmp(buffer, s_magic, sizeof(s_magic)) != 0 ||
        buffer[4] != USB_DOWNLOAD_PROTOCOL_VERSION ||
        buffer[5] != USB_DOWNLOAD_CMD_ENTER)
    {
        ESP_LOGW(tag, "ignored feature report 0xD0 (%u bytes)", length);
        return;
    }
    if (s_task == NULL || s_requested)
    {
        return;
    }
    s_requested = true;
    (void)xTaskNotifyGive(s_task);
}
