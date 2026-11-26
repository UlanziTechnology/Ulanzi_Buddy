# Buddy

[English](README.md) | 简体中文

> AI 编程助手：请先阅读 [AGENTS.md](AGENTS.md)。

本仓库是 Buddy 的开源可定制版本。Buddy 是一个 USB 桌面设备（ESP32-S3），带一颗 **RGB 灯**，内置**电磁阀**可以把顶部的蘑菇或其他 3D 打印件顶起再落回（弹跳）。
本仓库用开源固件替换官方固件（预编译在 `firmware/bin`，源码在 `firmware/`），通过 USB 由 `buddy/` 中的
`buddy` 命令行和 Python 库控制。自定义功能写成 `apps/` 中的主机脚本；脚本做不到时再修改固件。

## 使用

需要 Python 3.9+。

```bash
pip install -e .              # 在仓库目录执行
buddy setup                   # 首次使用：安装开源固件并检查设备
buddy led breathe green
buddy jump 2
buddy notify meeting          # 蓝灯闪 + 弹跳三下
buddy remind 25m 休息一下
buddy led off
```

```python
from buddy import Buddy

with Buddy() as b:
    b.notify("meeting")
    b.wait(60)
    b.led_off()
```

## 使用场景

把本仓库链接发给 AI 编程助手（Claude Code、Codex、Cursor 等），或下载本仓库后在 Agent 中打开，然后说清楚 Buddy **什么时候**响应、**怎么**响应（灯的颜色和模式、弹跳次数、亮多久）。
Agent 会先读 [AGENTS.md](AGENTS.md)，必要时安装固件，然后在 `apps/` 中写好脚本并运行。

现成示例：

| 对 Agent 说 | 结果 |
|---|---|
| 用 Buddy 做番茄钟：专注 25 分钟亮红灯，休息 5 分钟亮绿灯；启动时弹跳 1 下，开始休息弹跳 2 下，再次开始专注弹跳 3 下。 | [examples/pomodoro.py](examples/pomodoro.py) |
| 工作日 9:30 提醒拉伸、14:00 提醒开组会、18:00 提醒收尾，每天 12:00 提醒吃午饭；每次亮灯并弹跳，一分钟后关灯。 | [examples/daily_reminders.py](examples/daily_reminders.py) |

更多场景（由 Agent 现场编写）：

- **AI 助手：** “给 Claude Code 和 Codex 配置 Buddy，灯效统一：任务进行中亮黄灯，需要我确认时闪蓝灯，出错亮红灯，完成亮绿灯；用弹跳次数区分：Claude Code 完成弹跳 1 下，Codex 完成弹跳 2 下。”
- **会议：** “读取我的 Outlook 日历，每个会议开始前 5 分钟闪蓝灯并弹跳 3 下。”
- **CI：** “每 10 分钟检查一次我 GitHub 仓库最新的 CI，失败时亮红灯并弹跳 3 下，恢复时弹跳 2 下。”
- **代码评审：** “有人在 GitHub 上请我 review 时亮紫灯并弹跳 1 下。”
- **开机自启：** “开机后在后台运行每日提醒，不弹出控制台窗口，并告诉我怎么停止。”

## 文档

- [AGENTS.md](AGENTS.md)：命令、Python API 与规则（英文）
- [docs/protocol.md](docs/protocol.md)：USB HID 协议（英文）
- [docs/firmware.md](docs/firmware.md)：固件源码与编译（英文，ESP-IDF v6.0）
- [docs/official-firmware.md](docs/official-firmware.md)：官方固件与开源固件互相切换（英文）

## 许可证

固件与软件：Apache-2.0；`firmware/official/` 中的官方固件镜像除外。
