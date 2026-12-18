<p align="right">
  <strong>简体中文</strong> · <a href="test-report.md">English</a>
</p>

# 测试报告

报告日期：2026-12-19。本报告覆盖最终刷入的 FoloToy AI Passport 麦克风构建及其
Mac 端配套软件。

## 结果摘要

```text
构建：通过
主机测试：通过
设备测试：最终 8aa217… 构建通过
尚未验证：ChatGPT/微信/Safari/FaceTime/系统设置中的实际采集；
          长时间延迟/稳定性、反复重连、24/44.1/48 kHz 源参数；
          Siri 语音识别准确度
```

最终固件是
`8aa217447523f0f71c00108188b11bcb6efbfb10c06b5a184f0385e722dd9c08`
（应用 709,200 字节；合并镜像 774,736 字节；静态 DRAM 85,262 / 321,296 字节，
26.54%）。它获得该哈希的明确刷写同意后写入 `0x0`，`esptool.py` 报告
`Hash of data verified.`。设备启动后 Mac 辅助程序自动重连。已安装辅助程序的
Siri 入口构建 SHA-256 为
`8ae5f1d32bcedd9a03414c93a68a8d23e8ecce5fff7c452ba4ac0b5f936f15b1`。

之前有两个候选构建帮助定位了问题：一次主机渲染检查发现大面积软件阴影过慢，改为
叠层渐变光；随后真机截图尝试发现整屏 LVGL 快照无法分配。最终构建改用已有的 40 行
显示 flush 缓冲分块发送。刷入最终固件后，Mac 辅助程序又从单独的 Siri AI 应用
（`com.apple.campo`）改成该中国大陆 macOS 27.3 用户要求的系统 Siri 助手
（`com.apple.Siri`）。这次修正不需要改固件。

## 环境与命令

| 项目 | 实测值 |
| --- | --- |
| 主机 | Mac mini，arm64，macOS 27.3（build 26C62） |
| Xcode / clang | Xcode 27.3；Apple clang 21.0.0 |
| ESP-IDF | v5.5.3（本地源码 checkout） |
| 开发板 | FoloToy AI Passport，ESP32-C3，8 MB Flash，无 PSRAM |
| 已连接设备端口 | `/dev/cu.usbmodem21201`（Espressif USB Serial/JTAG） |
| 显示/UI 库 | 通过仓库 BSP 移植使用的 LVGL 9.5.0 |
| 固件目标 | ESP32-C3，仅有线 USB-C 麦克风 |

实际执行过的命令与检查：

```bash
./tools/validate.sh --static
./tools/validate.sh --firmware
./tools/validate.sh
make -C mac test
make -C mac build
make -C mac verify
python3 tools/stop_mic_stream.py --port /dev/cu.usbmodem21201
python3 .../folotoy-ai-passport-publisher/scripts/publisher.py \
  capture-screen --port /dev/cu.usbmodem21201 --output ai-passport-screen.png
python3 .../folotoy-ai-passport-publisher/scripts/publisher.py validate \
  --firmware build/FoloToy-AI-Passport-full.bin \
  --cover assets/images/ai-passport-microphone/cover-zh.png \
  --screen-capture assets/images/ai-passport-microphone/device-screen-linked.png
```

静态门禁覆盖仓库检查、保留的 BSP/demo 主机测试、麦克风协议/运行时测试、按键/UI
契约检查、Siri bundle 契约和分块截图契约。固件门禁在隔离的 ESP-IDF 目录中构建、
合并并校验镜像，然后复制到 `build/FoloToy-AI-Passport-full.bin`。Mac 测试以
`-Wall -Wextra -Werror` 和 AddressSanitizer/UndefinedBehaviorSanitizer 编译。

## 固件结果

| 产物 | 结果 | 大小 / 标识 |
| --- | --- | --- |
| 最终构建 | **构建通过；获得明确同意后已刷写** | 应用 709,200 字节；合并镜像 774,736 字节 |
| `build/FoloToy-AI-Passport-full.bin` | 布局通过，8 MB Flash，镜像位于 `0x0` | SHA-256 `8aa217447523f0f71c00108188b11bcb6efbfb10c06b5a184f0385e722dd9c08` |
| 静态 DRAM | 85,262 / 321,296 字节（26.54%） | 仅静态统计，不包含任务栈和运行时堆 |

固件只包含 USB 麦克风传输；ELF 中没有无线协议栈或传输特定字符串。USB 文本控制台
保持关闭，日志文本不会混入 PCM 字节；coredump 写入 Flash 已关闭。应用音频只存在于
RAM。截图路径使用显示器已有的 40 行 flush 缓冲，发送 8 个 240 × 40 条带；不申请
整屏 LVGL 快照，不额外分配 153,600 字节。

## 真机结果（最终 `8aa217…` 构建）

| 检查 | 结果 | 证据 |
| --- | --- | --- |
| 刷写与启动 | **通过** | `esptool.py --chip esp32c3 --port /dev/cu.usbmodem21201 --baud 460800 write_flash 0x0 build/FoloToy-AI-Passport-full.bin` 写入 774,736 字节并校验哈希。helper LaunchAgent 重新连接，CoreAudio 回到正常设备。 |
| CoreAudio 输入 | **通过** | `audio_input_probe 2` 报告 `AI Passport Microphone`、48 kHz、单声道、97,792 帧，97,728 帧非零，峰值 0.046509，整体 RMS −39.34 dBFS。之后一次 1 秒探针报告 48,603 / 48,640 帧非零。 |
| 实体短按 OK（静音/取消） | **通过（用户确认）** | 用户在最终刷写后确认短按；静音时屏幕显示 MUTED，恢复后显示 LIVE。之前的带探针基线也观察到静音时 helper `silent_flags` 增加，下一次 CoreAudio 探针恢复非零音频。 |
| 实体长按 OK（Siri） | **通过（用户确认）** | Mac 辅助程序修改后，用户确认按住 OK 约 0.6 秒会打开所要求的“嘿 Siri”/Apple 智能 Siri 界面。用户明确表示单独的 Siri AI 应用不是其地区需要的目标。 |
| Siri helper 集成 | **通过** | 主机伪串口测试发送 `HELLO`/INFO、音频帧和 STATUS `event=siri`；helper 记录 `Siri requested by long-press OK`，无启动错误。`open -b com.apple.Siri` 使 bundle `com.apple.Siri` 位于前台，用户也确认了界面。 |
| 设备 UI 显示 | **通过** | 最终固件的真实 240 × 320 截图显示暖橙玻璃布局、`Microphone`、`WIRED USB-C MIC`、`LINKED / STARTING STREAM...`、电量 `BAT 98%`、电平及两条按键提示。 |
| `FAP_SCREENSHOT_V1` 串口截图 | **STOP 后通过** | 停止 helper 并经 `streaming=0` 确认 STOP 生效后，官方 `capture-screen` 返回 `ok: true`，得到 240 × 320 RGB565LE 截图并写出相邻 `.fap-capture.json` 回执。采集时间 2026-12-19 01:04:42 +0800；截图 SHA-256 `1e373bb1c756ee868b9001b7e7b18b026ef78e04a8ed0570b088c2f2301fd29c`。 |
| 驱动/helper 安装 | **通过** | 虚拟输入与 helper 安装在用户 LaunchAgent 位置并取得 ad-hoc 签名，helper 正在运行。最终 helper SHA-256 为 `8ae5f1d32bcedd9a03414c93a68a8d23e8ecce5fff7c452ba4ac0b5f936f15b1`。 |

本报告不复述设备序列号。测试探针是诊断程序，不写音频文件。这些测量证明了本机上的
有线虚拟输入路径实时且非静音；不能保证每个应用的权限和输入选择行为。

### 验证中发现并解决的截图问题

无 PSRAM 设备上整屏 `lv_snapshot_take()` 分配返回 NULL，所以第一次截图命令没有
响应。实现改为在现有 40 行局部显示缓冲上注册 `LV_EVENT_FLUSH_START` 捕获回调。
在 Mac 主机以同样局部缓冲模式测试，240 × 320 截图恰好输出 153,600 字节，与整屏
`MUTED` 渲染逐字节一致。在设备上，`launchctl bootout` 可能留下最后一轮麦克风流，
残留音频帧会出现在截图头之前。官方 `capture-screen` 之前发送 `STOP` 并确认
`streaming=0` 解决了该问题；精确流程见指南与
[`tools/stop_mic_stream.py`](../../../tools/stop_mic_stream.py)。

## 主机测试结果

| 检查 | 结果 |
| --- | --- |
| 仓库静态门禁与保留的 BSP/demo 测试 | **通过** |
| `tests/test_mic_protocol.c` | **通过**：CRC 向量、编解码、部分输入、损坏 CRC/载荷、重同步、INFO 与非法字段 |
| `tests/test_mic_runtime.c` | **通过**：静音、一次性 Siri 请求锁存、链路状态、电平/电量限幅、计数 |
| 按键/UI 契约测试 | **通过**：OK 点击发布静音，OK 长按发布 Siri 请求；`WIRED USB-C MIC`、`HOLD OK / ASK SIRI`、`TAP OK / MUTE`；helper 使用 `com.apple.Siri` 而非 Siri AI；截图使用 flush 条带 |
| Mac `test_mic_stream` | **通过**（ASan/UBSan）：增量解析、重同步、错误 CRC/格式拒绝 |
| Mac `test_pcm_resampler` | **通过**（ASan/UBSan）：归一化、3 倍插值、分块计数、重置与欠载行为 |
| Mac `test_audio_ring` | **通过**（ASan/UBSan）：单生产者/单消费者、溢出/欠载、清空、预填充 |
| Mac `test_mic_receiver` | **通过**（ASan/UBSan）：USB 接收管线、流边界切分、INFO/pong 检测、Siri 事件行检测、序号缺口、flags、错误帧拒绝 |
| Mac 构建验证 | **通过**：plist 检查、ad-hoc `codesign --verify`、驱动/辅助程序的 `x86_64 arm64` 通用构建、`file`/`lipo`/`otool` 检查，仅链接 CoreAudio/CoreFoundation |
| Siri 事件集成（主机伪串口） | **通过**：helper 记录 `Siri requested by long-press OK` 且无启动错误；`open -b com.apple.Siri` 后前台应用 bundle ID 为 `com.apple.Siri`，随后用户确认界面 |
| 主机 LVGL 捕获 | **通过**：使用 240 × 40 局部显示缓冲，`mic_ui_capture_screen` 输出 153,600 字节，与整屏 `MUTED` 渲染逐字节一致 |
| 主机 LVGL 预览渲染 | **通过（仅预览）**：同一份控件源码在 240 × 320 上渲染出 `READY`、`LIVE`、`MUTED`；`ui-*.png` 明确标注为 UI 预览，不是串口截图 |
| 社区发布工具本地校验 | **通过**：774,736 字节固件、中英文 1152 × 1536 3:4 封面，以及带真实回执的 240 × 320 串口截图；无账号、上传或修改 |

## 音频参数选择

| 候选 | 线上 PCM 速率 | 决定 |
| --- | ---: | --- |
| 16 kHz / 16-bit / 单声道 | 32,000 B/s | **已实现并通过真机验证**，20 ms 帧（含帧头 664 字节）。 |
| 24 kHz / 16-bit / 单声道 | 48,000 B/s | **理论可行；未实现或测试。** |
| 44.1 kHz / 16-bit / 单声道 | 88,200 B/s | **理论可行；未实现或测试。** 需要新的时钟与宿主重采样测试。 |
| 48 kHz / 16-bit / 单声道 | 96,000 B/s | **理论可行；未实现或测试。** 虚拟输出为 48 kHz 浮点，线上源仍为 16 kHz。 |

USB Full-Speed 线率为 12 Mbit/s，16 kHz 规格约占其 2.2%。ES8311/I2S 路径与 USB
带宽理论上可承载更高速率的候选，但不属于本构建。

## 硬件可行性与交付路线

ESP32-C3 USB Serial/JTAG 控制器是固定功能设备，无法实现 USB Audio Class。交付路线
因此采用 USB CDC 加 Mac Audio Server 插件与辅助程序来创建系统虚拟输入。它明确是
替代路线，不是零安装的原生 USB 麦克风。不涉及额外接线、更换芯片、修改 PCB、云服务
或设备端录音。

Mac 辅助程序的长按动作使用系统 Siri 助手（`com.apple.Siri`）。在这台中国大陆
macOS 27.3 Mac 上，它是“嘿 Siri”/Apple 智能 Siri 界面，不是另一个新一代 Siri AI
应用。

## 剩余验证

- ChatGPT、微信、Safari、FaceTime 与系统设置中的采集，包括麦克风权限与输入选择。
- 长时间运行、端到端延迟、CPU 负载下的掉帧，以及拔线、进程重启和 Mac 重启后重连。
- 24 kHz、44.1 kHz 与 48 kHz 源参数。
- Siri 语音识别准确度（本报告验证所要求的界面能打开，不验证转写或回答质量）。
- 串口截图回执有效期为 24 小时；如果稍后准备投稿，请按指南流程重新采集。

精确刷写、安装、恢复与界面说明见[指南](guide.zh_CN.md)、[协议](protocol.zh_CN.md)
与[恢复教程](recovery.zh_CN.md)。发布文案与准备好的素材见
[社区发布资料包](community-release.zh_CN.md)。
