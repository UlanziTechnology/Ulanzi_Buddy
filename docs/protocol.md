# Buddy protocol

The open firmware is a USB HID device: VID:PID `303A:4004`, product "Buddy Open", serial number = chip MAC.
Most users should use the `buddy` CLI or Python library; this page is for writing your own client.

## USB HID

One vendor collection (Usage Page `0xFF00`, Usage `0x0001`) with three reports:

| Report ID | Type | Size | Use |
|---|---|---|---|
| `0x01` | Output (host → device) | 63 bytes | text stream |
| `0x01` | Input (device → host) | 63 bytes | text stream |
| `0xD0` | Feature | 7 bytes | capabilities, download mode |

Text report layout: `[0x01][len 0-62][data × len][zero padding]`. The data of consecutive reports is one byte
stream, cut into lines as described below; a line may span reports and a report may hold several lines.
Example: `jump 2\n` is sent as `01 07 6A 75 6D 70 20 32 0A 00 …`.

Feature report `0xD0` (the same request exists in the official firmware):

| Request | Payload | Meaning |
|---|---|---|
| GET_REPORT | `42 44 59 21` `01` `caps` `00` | `"BDY!"`, version 1; `caps` bit0 = download mode, bit1 = this text protocol (open firmware: `0x03`) |
| SET_REPORT | `42 44 59 21` `01` `01` `00` | restart into ROM download mode (serial port `303A:1001`) |

## Connecting

- Find `303A:4004` with product "Buddy Open" (or check `caps` bit1), open it with hidapi.
- Handshake: send an empty line, then `info`, and check that `version` starts with `buddy-open`.
- Several programs may open the device at once, and every program receives every input report.
  Run one command at a time (the `buddy` library uses a file lock) and ignore replies you did not wait for.
- No logs are sent over USB.
- Linux: allow access with a udev rule, e.g. in `/etc/udev/rules.d/70-buddy.rules`:
  `SUBSYSTEM=="hidraw", ATTRS{idVendor}=="303a", ATTRS{idProduct}=="4004", TAG+="uaccess"`

## Framing

- Host → device: one command per line, terminated by `\n` or `\r`, max 255 bytes, case-insensitive.
  Lines starting with `#` are ignored.
- Device → host: **exactly one reply line** per command, terminated by `\r\n`:
  - `OK` or `OK {json}` on success;
  - `ERR <code> <message>` on failure.
- Events: `EVT {json}`, which may appear between any two lines.
- Any other line: ignore.

## Commands

| Command | Description | Reply |
|---|---|---|
| `ping` | Connectivity check | `{"pong":true}` |
| `info` | Firmware version and hardware revision | `{"version":"buddy-open 1.0.0","hw":"REV1"}` |
| `help` | Command usage list | `{"commands":["ping","info",…]}` |
| `led` | Query LED state | `{"mode":"constant","r":0,"g":0,"b":255,"ms":0}` |
| `led off` | Turn off | new state, as above |
| `led <color>` / `led <r> <g> <b>` | Solid color | new state |
| `led blink <color>\|<r> <g> <b> [ms]` | Blink, `ms` = toggle interval 1-60000 (default 500) | new state |
| `led breathe <color>\|<r> <g> <b> [ms]` | Breathe, `ms` = period 100-60000 (default 2000) | new state |
| `led rainbow` | Color cycle | new state (`mode` = `rainbow`) |
| `jump [count] [duration_ms] [interval_ms]` | Solenoid jumps. count 1-255 (default 1), on-time 1-5000 ms (default 80), gap 0-5000 ms (default 150). A new command interrupts a running sequence | `{"count":1,"duration_ms":80,"interval_ms":150}` |
| `jump stop` | Stop jumping immediately | `OK` |
| `reboot` | Restart ~100 ms after replying | `OK` |

Color names: `red green blue white yellow orange cyan purple pink`.

### Solenoid thermal budget

Token bucket: 12000 ms of on-time capacity, refilled at 200 ms per second (20% long-term duty).

- `count × duration_ms` above 12000 in one command → `ERR out_of_range`.
- Not enough budget → `ERR busy solenoid cooling down, retry in N s`.

## Events

| Event | When |
|---|---|
| `EVT {"event":"boot"}` | Firmware started (sent at startup, usually before a host has opened the device) |

## Error codes

| code | Meaning |
|---|---|
| `unknown_command` | Unknown command |
| `bad_args` | Wrong number or format of arguments |
| `out_of_range` | Value out of range |
| `busy` | Solenoid cooling down |
| `hw_error` | Driver rejected the request |
| `line_too_long` | Line longer than 255 bytes |

## Example session

```text
> info
< OK {"version":"buddy-open 1.0.0","hw":"REV1"}
> led blink blue 300
< OK {"mode":"blink","r":0,"g":0,"b":255,"ms":300}
> jump 2
< OK {"count":2,"duration_ms":80,"interval_ms":150}
> led magenta
< ERR bad_args color must be a name (red green blue white yellow orange cyan purple pink) or three numbers 0-255
```

## Versioning

`info.version` follows semantic versioning (`buddy-open MAJOR.MINOR.PATCH`). New commands or JSON fields bump
MINOR; changing the meaning or format of an existing command bumps MAJOR.
