/* SPDX-License-Identifier: Apache-2.0 */
/*
 * @file usb_hid_port.c
 * @brief TinyUSB vendor HID device carrying the Buddy text protocol.
 */

#include "usb_hid_port.h"

#include <stdio.h>
#include <string.h>

#include "class/hid/hid_device.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "tinyusb.h"
#include "tinyusb_default_config.h"
#include "usb_download.h"

/* Espressif VID with the default TinyUSB PID for a HID-only device. */
#define USB_HID_PORT_VID              0x303AU
#define USB_HID_PORT_PID              0x4004U
#define USB_HID_PORT_BCD_DEVICE       0x0100U

#define USB_HID_PORT_REPORT_ID        0x01U
#define USB_HID_PORT_REPORT_SIZE      63U                        /* without the report ID */
#define USB_HID_PORT_DATA_MAX         (USB_HID_PORT_REPORT_SIZE - 1U)
#define USB_HID_PORT_EP_SIZE          64U
#define USB_HID_PORT_EP_OUT           0x01U
#define USB_HID_PORT_EP_IN            0x81U
#define USB_HID_PORT_POLL_MS          1U

#define USB_HID_PORT_QUEUE_DEPTH      16U
#define USB_HID_PORT_TASK_STACK       4096U
#define USB_HID_PORT_TASK_PRIORITY    5U
/* Max wait for queue space or a free IN endpoint before data is dropped. */
#define USB_HID_PORT_TX_TIMEOUT_MS    50U

#define USB_HID_PORT_CONFIG_LENGTH    (TUD_CONFIG_DESC_LEN + TUD_HID_INOUT_DESC_LEN)

struct usb_hid_port_report
{
    uint8_t data[USB_HID_PORT_REPORT_SIZE]; /* [len][bytes...] */
};

static const char *tag = "usb_hid";

static usb_hid_port_rx_cb_t s_rx_cb;
static void *s_rx_context;
static QueueHandle_t s_rx_queue;
static QueueHandle_t s_tx_queue;
static SemaphoreHandle_t s_tx_lock;
static bool s_initialized;
static char s_serial[13];

static const tusb_desc_device_t s_device_descriptor =
{
    .bLength = sizeof(tusb_desc_device_t),
    .bDescriptorType = TUSB_DESC_DEVICE,
    .bcdUSB = 0x0200,
    .bDeviceClass = TUSB_CLASS_UNSPECIFIED,
    .bDeviceSubClass = 0x00,
    .bDeviceProtocol = 0x00,
    .bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE,
    .idVendor = USB_HID_PORT_VID,
    .idProduct = USB_HID_PORT_PID,
    .bcdDevice = USB_HID_PORT_BCD_DEVICE,
    .iManufacturer = 0x01,
    .iProduct = 0x02,
    .iSerialNumber = 0x03,
    .bNumConfigurations = 0x01,
};

static const uint8_t s_report_descriptor[] =
{
    0x06, 0x00, 0xFF,                     /* Usage Page (Vendor 0xFF00) */
    0x09, 0x01,                           /* Usage (0x01) */
    0xA1, 0x01,                           /* Collection (Application) */
    0x15, 0x00,                           /*   Logical Minimum (0) */
    0x26, 0xFF, 0x00,                     /*   Logical Maximum (255) */
    0x75, 0x08,                           /*   Report Size (8) */
    0x85, USB_HID_PORT_REPORT_ID,         /*   Report ID (0x01): text stream */
    0x95, USB_HID_PORT_REPORT_SIZE,       /*   Report Count (63) */
    0x09, 0x01,                           /*   Usage (0x01) */
    0x81, 0x02,                           /*   Input (Data, Var, Abs) */
    0x95, USB_HID_PORT_REPORT_SIZE,       /*   Report Count (63) */
    0x09, 0x02,                           /*   Usage (0x02) */
    0x91, 0x02,                           /*   Output (Data, Var, Abs) */
    0x85, USB_DOWNLOAD_REPORT_ID,         /*   Report ID (0xD0): capabilities / download mode */
    0x95, USB_DOWNLOAD_REPORT_SIZE,       /*   Report Count (7) */
    0x09, 0x03,                           /*   Usage (0x03) */
    0xB1, 0x02,                           /*   Feature (Data, Var, Abs) */
    0xC0,                                 /* End Collection */
};

static const uint8_t s_config_descriptor[] =
{
    TUD_CONFIG_DESCRIPTOR(1, 1, 0, USB_HID_PORT_CONFIG_LENGTH, 0, 500),
    TUD_HID_INOUT_DESCRIPTOR(0,
                             4,
                             HID_ITF_PROTOCOL_NONE,
                             sizeof(s_report_descriptor),
                             USB_HID_PORT_EP_OUT,
                             USB_HID_PORT_EP_IN,
                             USB_HID_PORT_EP_SIZE,
                             USB_HID_PORT_POLL_MS),
};

_Static_assert(sizeof(s_config_descriptor) == USB_HID_PORT_CONFIG_LENGTH,
               "USB configuration descriptor length mismatch");

static const char *s_strings[] =
{
    (const char[]){0x09, 0x04},           /* English (US) */
    "Espressif",
    "Buddy Open",
    s_serial,                             /* chip MAC, to tell several devices apart */
    "Buddy Open HID",
};

/**
 * @brief Pass received text reports to the receive callback.
 * @param  arg: task argument, unused.
 */
static void usb_hid_port_rx_task(void *arg)
{
    (void)arg;
    struct usb_hid_port_report report;

    while (true)
    {
        if (xQueueReceive(s_rx_queue, &report, portMAX_DELAY) != pdTRUE)
        {
            continue;
        }
        const uint8_t length = report.data[0];
        if (length > 0U && length <= USB_HID_PORT_DATA_MAX)
        {
            s_rx_cb(&report.data[1], length, s_rx_context);
        }
    }
}

/**
 * @brief Send queued input reports when the IN endpoint is free.
 * @param  arg: task argument, unused.
 */
static void usb_hid_port_tx_task(void *arg)
{
    (void)arg;
    struct usb_hid_port_report report;

    while (true)
    {
        if (xQueueReceive(s_tx_queue, &report, portMAX_DELAY) != pdTRUE)
        {
            continue;
        }
        const TickType_t start = xTaskGetTickCount();
        while (tud_mounted() && !tud_hid_ready())
        {
            if (xTaskGetTickCount() - start >= pdMS_TO_TICKS(USB_HID_PORT_TX_TIMEOUT_MS))
            {
                break;
            }
            vTaskDelay(1);
        }
        if (!tud_mounted() || !tud_hid_ready())
        {
            continue; /* host gone or not reading: drop */
        }
        if (!tud_hid_report(USB_HID_PORT_REPORT_ID, report.data, sizeof(report.data)))
        {
            ESP_LOGW(tag, "input report not sent");
        }
    }
}

/**
 * @brief Clear queued data when the host goes away.
 */
static void usb_hid_port_event(tinyusb_event_t *event, void *arg)
{
    (void)arg;
    if (event != NULL && event->id == TINYUSB_EVENT_DETACHED)
    {
        if (s_rx_queue != NULL)
        {
            xQueueReset(s_rx_queue);
        }
        if (s_tx_queue != NULL)
        {
            xQueueReset(s_tx_queue);
        }
    }
}

esp_err_t usb_hid_port_init(usb_hid_port_rx_cb_t rx_cb, void *context)
{
    if (rx_cb == NULL)
    {
        return ESP_ERR_INVALID_ARG;
    }
    if (s_initialized)
    {
        return ESP_ERR_INVALID_STATE;
    }

    uint8_t mac[6] = {0};
    (void)esp_read_mac(mac, ESP_MAC_BASE);
    snprintf(s_serial, sizeof(s_serial), "%02X%02X%02X%02X%02X%02X",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);

    s_rx_cb = rx_cb;
    s_rx_context = context;
    s_rx_queue = xQueueCreate(USB_HID_PORT_QUEUE_DEPTH, sizeof(struct usb_hid_port_report));
    s_tx_queue = xQueueCreate(USB_HID_PORT_QUEUE_DEPTH, sizeof(struct usb_hid_port_report));
    s_tx_lock = xSemaphoreCreateMutex();
    if (s_rx_queue == NULL || s_tx_queue == NULL || s_tx_lock == NULL)
    {
        return ESP_ERR_NO_MEM;
    }
    esp_err_t err = usb_download_init();
    if (err != ESP_OK)
    {
        return err;
    }
    if (xTaskCreate(usb_hid_port_rx_task, "usb_hid_rx", USB_HID_PORT_TASK_STACK, NULL,
                    USB_HID_PORT_TASK_PRIORITY, NULL) != pdPASS ||
        xTaskCreate(usb_hid_port_tx_task, "usb_hid_tx", USB_HID_PORT_TASK_STACK, NULL,
                    USB_HID_PORT_TASK_PRIORITY, NULL) != pdPASS)
    {
        return ESP_ERR_NO_MEM;
    }

    tinyusb_config_t config = TINYUSB_DEFAULT_CONFIG();
    config.descriptor.device = &s_device_descriptor;
    config.descriptor.full_speed_config = s_config_descriptor;
    config.descriptor.string = s_strings;
    config.descriptor.string_count = sizeof(s_strings) / sizeof(s_strings[0]);
    config.event_cb = usb_hid_port_event;
    err = tinyusb_driver_install(&config);
    if (err != ESP_OK)
    {
        return err;
    }

    s_initialized = true;
    ESP_LOGI(tag, "USB HID ready: %04X:%04X, serial %s", USB_HID_PORT_VID, USB_HID_PORT_PID, s_serial);
    return ESP_OK;
}

esp_err_t usb_hid_port_write(const uint8_t *data, size_t length)
{
    if (data == NULL && length > 0U)
    {
        return ESP_ERR_INVALID_ARG;
    }
    if (!s_initialized || !tud_mounted())
    {
        return ESP_ERR_INVALID_STATE;
    }

    esp_err_t result = ESP_OK;
    xSemaphoreTake(s_tx_lock, portMAX_DELAY);
    size_t offset = 0U;
    while (offset < length)
    {
        struct usb_hid_port_report report = {0};
        size_t chunk = length - offset;
        if (chunk > USB_HID_PORT_DATA_MAX)
        {
            chunk = USB_HID_PORT_DATA_MAX;
        }
        report.data[0] = (uint8_t)chunk;
        memcpy(&report.data[1], data + offset, chunk);
        if (xQueueSend(s_tx_queue, &report, pdMS_TO_TICKS(USB_HID_PORT_TX_TIMEOUT_MS)) != pdTRUE)
        {
            result = ESP_ERR_TIMEOUT;
            break;
        }
        offset += chunk;
    }
    xSemaphoreGive(s_tx_lock);
    return result;
}

bool usb_hid_port_is_connected(void)
{
    return s_initialized && tud_mounted();
}

/* ------------------------------------------------------------------ TinyUSB callbacks */

uint8_t const *tud_hid_descriptor_report_cb(uint8_t instance)
{
    (void)instance;
    return s_report_descriptor;
}

uint16_t tud_hid_get_report_cb(uint8_t instance,
                               uint8_t report_id,
                               hid_report_type_t report_type,
                               uint8_t *buffer,
                               uint16_t requested_length)
{
    (void)instance;
    if (report_type == HID_REPORT_TYPE_FEATURE && report_id == USB_DOWNLOAD_REPORT_ID)
    {
        return usb_download_get_feature(buffer, requested_length);
    }
    return 0U;
}

void tud_hid_set_report_cb(uint8_t instance,
                           uint8_t report_id,
                           hid_report_type_t report_type,
                           uint8_t const *buffer,
                           uint16_t buffer_size)
{
    (void)instance;
    if (buffer == NULL)
    {
        return;
    }
    if (report_type == HID_REPORT_TYPE_FEATURE && report_id == USB_DOWNLOAD_REPORT_ID)
    {
        usb_download_set_feature(buffer, buffer_size);
        return;
    }

    /* Interrupt OUT data keeps the report ID in the first byte (report_id is 0);
     * a SET_REPORT(Output) on the control endpoint arrives with the ID removed. */
    const uint8_t *payload = buffer;
    uint16_t size = buffer_size;
    if (report_id == 0U)
    {
        if (size == 0U || buffer[0] != USB_HID_PORT_REPORT_ID)
        {
            return;
        }
        payload++;
        size--;
    }
    else if (report_id != USB_HID_PORT_REPORT_ID)
    {
        return;
    }
    if (size == 0U)
    {
        return;
    }

    struct usb_hid_port_report report = {0};
    memcpy(report.data, payload, size < sizeof(report.data) ? size : sizeof(report.data));
    if (xQueueSend(s_rx_queue, &report, 0) != pdTRUE)
    {
        ESP_LOGW(tag, "receive queue full, report dropped");
    }
}
