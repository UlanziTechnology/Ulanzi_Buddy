idf_component_register(SRCS "src/boot_guard.c"
                       INCLUDE_DIRS "include"
                       PRIV_REQUIRES esp_system
                                     esp_timer
                                     esp_hal_usb
                                     hal
                                     soc
                                     log)
