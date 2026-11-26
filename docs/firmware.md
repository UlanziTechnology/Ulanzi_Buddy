# Firmware

The open firmware sources live in `firmware/` (ESP-IDF project, target `esp32s3`, 4 MB flash).

## Environment

- ESP-IDF v6.0: install it with the
  [Espressif guide](https://docs.espressif.com/projects/esp-idf/en/latest/esp32s3/get-started/) and work in an
  ESP-IDF terminal.
- Python packages for flashing come with ESP-IDF (or `pip install -e .` for the `buddy` tool).

## Build and flash

```bash
buddy build                       # = idf.py build in firmware/, output in firmware/build
buddy flash firmware/build        # app only; add --full for the complete image
```

- `buddy flash` sends the HID download request (`0xD0`), waits for the ROM download port `303A:1001` and flashes
  it with esptool. `idf.py flash` works only while the chip is already in download mode.
- If the firmware crashes (panic or watchdog) 3 times in a row within 10 s of boot, `boot_guard` restarts into
  download mode, so `buddy flash --full` still works. Otherwise use the boot button: see
  [official-firmware.md](official-firmware.md).
- Logs (`ESP_LOG`) go to UART0 (GPIO43 TX / GPIO44 RX, 115200), not to USB.
- `buddy build --export` copies the build into `firmware/bin` (the prebuilt images used by `buddy setup`).

Custom firmware does not have to keep the text protocol in `buddy_cmd` or work with the `buddy` tool.

## Layout

```text
firmware/
  CMakeLists.txt          project, version (PROJECT_VER)
  sdkconfig.defaults      configuration defaults
  partitions.csv
  main/app_main.c         entry: board, drivers, USB transport, command handler
  components/
    board/                pin map (board_config.h), hardware revision detection and name
    boot_guard/           enter download mode after repeated crashes
    drivers/              drv_led (RGB effects), drv_solenoid (jump sequences, coil protection)
    transport/            usb_hid_port: TinyUSB HID text stream; usb_download: report 0xD0
    buddy_cmd/            text protocol (docs/protocol.md)
  bin/                    prebuilt images, flasher_args.json, manifest.json
  official/               official firmware image (for restoring, not open source)
```

## Hardware

| Function | GPIO |
|---|---|
| RGB LED R / G / B | 6 / 4 / 5 |
| Boost enable | 1 |
| Solenoid | 38 |
| Boot button (pinhole, download mode at power-up) | 0 |
| Hardware revision ADC | 8 |
| USB D- / D+ | 19 / 20 |
| UART0 TX / RX (logs) | 43 / 44 |

- Keep solenoid on-time short and the average duty low (see `drv_solenoid`); the coil overheats otherwise.
- USB runs on the USB OTG peripheral (TinyUSB). ROM download mode uses USB-Serial-JTAG on the same pins
  (GPIO19/20); `usb_download` and `boot_guard` hand the PHY back before restarting into it.
