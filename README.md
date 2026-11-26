# Buddy

English | [简体中文](README.zh-CN.md)

> AI agents: read [AGENTS.md](AGENTS.md) first.

This repository is the open, customizable edition of Buddy, a USB desk device (ESP32-S3) with an **RGB LED** and a
**solenoid** that makes the topper (a mushroom or any 3D-printed figure) jump. It replaces the official firmware with
an open firmware (prebuilt in `firmware/bin`, sources in `firmware/`), controlled over USB by the `buddy` CLI and
Python library in `buddy/`. Custom features are host scripts in `apps/`, or firmware changes when a script cannot do
it.

## Usage

Requires Python 3.9+.

```bash
pip install -e .              # in the repository folder
buddy setup                   # first time: installs the open firmware and checks the device
buddy led breathe green
buddy jump 2
buddy notify meeting          # blue blink + three jumps
buddy remind 25m "Take a break"
buddy led off
```

```python
from buddy import Buddy

with Buddy() as b:
    b.notify("meeting")
    b.wait(60)
    b.led_off()
```

## Use cases

Give your AI agent (Claude Code, Codex, Cursor, ...) the link to this repository, or download it and open it in the
agent. Then say **when** Buddy should react and **how** (light color and mode, number of jumps, how long the light
stays on). The agent reads [AGENTS.md](AGENTS.md), installs the firmware if needed, writes a script in `apps/` and
runs it.

Ready-made examples:

| Say to the agent | Result |
|---|---|
| Pomodoro with Buddy: 25 minutes red for focus, 5 minutes green for the break; jump once at the start, twice when a break starts and three times when focus starts again. | [examples/pomodoro.py](examples/pomodoro.py) |
| On weekdays remind me to stretch at 9:30, of the team sync at 14:00 and to wrap up at 18:00; remind me of lunch at 12:00 every day. Each with a light and jumps, light off after a minute. | [examples/daily_reminders.py](examples/daily_reminders.py) |

More ideas (the agent writes them):

- **AI agents:** "Set up Buddy for Claude Code and Codex with the same lights: yellow while a task is running, blink
  blue when you need my approval, red on an error, green when done. Tell them apart by jumps: Claude Code jumps once,
  Codex twice."
- **Meetings:** "Read my Outlook calendar and blink blue with three jumps 5 minutes before each meeting."
- **CI:** "Check the latest CI run of my GitHub repo every 10 minutes; jump three times with a red light when it fails, twice when it passes again."
- **Pull requests:** "Jump once with a purple light when someone requests my review on GitHub."
- **Autostart:** "Start the daily reminders at login without a console window, and tell me how to stop them."

## Documentation

- [AGENTS.md](AGENTS.md): commands, Python API and rules
- [docs/protocol.md](docs/protocol.md): USB HID protocol
- [docs/firmware.md](docs/firmware.md): firmware sources and build (ESP-IDF v6.0)
- [docs/official-firmware.md](docs/official-firmware.md): switching between official and open firmware

## License

Firmware and software: Apache-2.0, except the official firmware image in `firmware/official/`.
