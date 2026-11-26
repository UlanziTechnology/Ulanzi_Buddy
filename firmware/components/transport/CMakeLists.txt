idf_component_register(SRCS "src/usb_hid_port.c"
                            "src/usb_download.c"
                       INCLUDE_DIRS "include"
                       PRIV_INCLUDE_DIRS "private_include"
                       PRIV_REQUIRES esp_tinyusb
                                     esp_hw_support
                                     esp_system
                                     esp_hal_usb
                                     hal
                                     soc
                                     freertos
                                     log)
