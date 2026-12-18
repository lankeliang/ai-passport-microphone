<p align="right">
  <strong>简体中文</strong> · <a href="README.md">English</a>
</p>

# AI Passport Microphone

本项目把 FoloToy AI Passport 改造成 Mac mini 的有线 USB-C 外接麦克风。设备只负责
采集与传输：ES8311 麦克风 → I2S → 带帧的 16 kHz PCM → USB Serial/JTAG CDC →
Mac 虚拟输入设备。它没有语音识别、AI 处理、转写、云上传、文字结果或设备端录音文件。
点按 `OK` 静音；长按 `OK` 让 Mac 呼出 Siri。

## 最终技术决策

ESP32-C3 的 USB Serial/JTAG 控制器是固定功能 CDC/JTAG，无法实现 USB Audio Class。
因此交付路线是 USB-C CDC 加 Mac Audio Server 插件与辅助程序。它是明确的替代路线，
不是零安装的原生 USB 麦克风。

| 路线 | Mac 软件 | macOS 原生输入 | 硬件结论 |
| --- | --- | --- | --- |
| USB-C + USB Audio Class | 不需要 | 是 | **硬件不支持。** ESP32-C3 没有可配置的 USB OTG 控制器，也没有 UAC 端点。 |
| USB-C CDC + Mac 辅助程序 | 需要辅助程序和虚拟输入插件 | 否；系统虚拟输入设备 | **已实现并通过真机验证。** 16 kHz/16-bit/单声道 PCM 经带帧协议通过固定 USB CDC 端口传输。它是唯一麦克风传输。 |

macOS 中的 `AI Passport Microphone` 设备名由 Mac 端虚拟输入插件创建。它不是 USB
Audio Class 设备名，在安装该软件之前不会存在。

### 设备行为

设备启动后直接进入唯一的 USB-C 传输。屏幕采用呼应参考图的暖橙玻璃卡片：`Microphone`
标题、`WIRED USB-C MIC` 标签、USB 状态（`READY`、`LINKED`、`LIVE`、`MUTED` 或
`ERROR`）、发光输入电平条，以及电量监测可用时的电池百分比。短按实体 `OK` 切换
静音/取消静音；按住 `OK` 约半秒会向 Mac 辅助程序发送一次性 Siri 请求，长按不会
同时切换静音。

Mac 辅助程序会同时等待 USB CDC 端口和隐藏虚拟输入接收设备。连接后它发送
`HELLO`，校验 INFO 帧，再发送 `START` 和 `PING`；在 `pong=1` 状态帧之前忽略音频。
如果串口仍打开但连续 3 秒没有音频，它会关闭会话并重连，重新执行 INFO 校验与
START/PING 屏障。

辅助程序收到长按事件后会打开系统 Siri 助手（`com.apple.Siri`）——与菜单栏或快捷键
唤出的“嘿 Siri”是同一个界面。在中国大陆的 macOS 27.3 环境中，这个传统 Siri 界面
就是当前可用的 Apple 智能 Siri 入口；不会打开另一个新一代 Siri AI 应用
（`com.apple.campo`）。需要先完成 Siri 设置并保持 Mac 解锁。该唤起路径不需要辅助
功能权限。

支持决策的硬件证据：

- [ESP-IDF 5.5.3 — USB Serial/JTAG 控制器控制台](https://docs.espressif.com/projects/esp-idf/en/v5.5.3/esp32c3/api-guides/usb-serial-jtag-console.html)：
  固定功能串口/JTAG 控制器，不能重新配置为其他 USB 设备类。
- [FoloToy AI Passport 音频 BSP](../../../components/bsp/include/bsp_pins.h)：
  ES8311 麦克风、I2S0 以及本应用使用的硬件引脚。

## 音频参数

USB 模式采用 **16 kHz、16 位有符号小端、单声道 PCM**，每个音频帧 **20 ms**
（320 个采样，640 字节 PCM；含 24 字节帧头后为 664 字节）。PCM 持续速率为
32,000 字节/秒，不计 USB 传输层自身开销的线上持续速率为 33,200 字节/秒。

ES8311/I2S 路径与 USB 带宽理论上可以承载 24 kHz、44.1 kHz、48 kHz 单声道，但本版本
没有实现或真机验证这些参数。Mac 辅助程序向系统提供 48 kHz 浮点虚拟输入，普通
macOS 应用无需了解设备的 16 kHz 协议。

## 交付状态

| 状态标记 | 范围 |
| --- | --- |
| **已完成** | 硬件与协议调研；带设备端状态界面的单一 USB 固件；Mac 虚拟音频驱动与辅助程序；协议、构建、安装、使用和恢复文档。 |
| **已通过真机验收（最终构建）** | 已刷入最终构建；CDC INFO/START/STOP/PING 与 16 kHz PCM 分帧通过；虚拟输入以 48 kHz 出现，CoreAudio 采到非静音音频。暖橙玻璃 UI 已通过串口拍照，短按 OK 可静音/取消静音，长按 OK 可打开系统 Siri 的“嘿 Siri”界面。 |
| **尚未验证** | ChatGPT、微信、Safari、FaceTime 与系统设置中的实际采集；长时间稳定性和延迟；反复拔插恢复；24 kHz、44.1 kHz、48 kHz 源参数；Siri 语音识别准确度。 |
| **硬件不支持** | ESP32-C3 USB Serial/JTAG 控制器上的原生 USB Audio Class。 |

详细结果见[测试报告](test-report.zh_CN.md)。每次刷写只使用用户明确同意的镜像。

## 文档

- [安装与使用指南](guide.zh_CN.md)：构建并安装 Mac 路线、在明确同意后刷写、选择麦克风，
  以及显示与按键说明。
- [协议](protocol.zh_CN.md)：完整帧头、CRC、命令及 USB CDC 传输细节。
- [测试报告](test-report.zh_CN.md)：环境、实际结果、证据和真机验收清单。
- [恢复教程](recovery.zh_CN.md)：精确备份、仓库基线恢复与官方固件恢复路径。
- [Mac 实现说明](../../../mac/README.zh_CN.md)：CoreAudio 对象模型、辅助程序内部结构
  与主机验证边界。
- [社区发布资料包](community-release.zh_CN.md)：准备好的双语标题、简介、使用说明、
  封面图与截图。

源码结构：

- `main/`：麦克风应用、运行时状态、显示 UI 与 USB 传输。
- `components/mic_protocol/`：纯 C 帧编码、解析和 CRC。
- `mac/`：Audio Server 插件、CoreAudio 辅助程序、串口/码流/重采样模块、构建脚本和
  主机测试。
- `tests/`：主机协议/运行时测试与仓库契约检查。
- `tools/backup_firmware.sh`：刷写前可选的精确 8 MB 读回。
- `build/`（Git 忽略）：固件、构建归档和本地交付产物。

本设计不要求额外购买硬件、更换芯片、修改 PCB、增加接线，也不使用云服务或在设备上
持久保存音频。
