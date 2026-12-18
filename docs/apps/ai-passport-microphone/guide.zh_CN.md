<p align="right">
  <strong>简体中文</strong> · <a href="guide.md">English</a>
</p>

# 构建、安装与使用

本路线是替代方案：Mac 需要安装一个小型 Audio Server 插件和一个命令行辅助程序。
它不是免安装的 UAC 麦克风。固件只采集和传输；辅助程序只接收音频并送入虚拟
输入；插件只把这个输入提供给 CoreAudio。

## 前提

- FoloToy AI Passport，ESP32-C3，8 MB Flash、无 PSRAM，带内置麦克风。不需要改线、
  换芯片或改 PCB。
- 一根支持数据的 USB-C 线。只能充电的线会供电，但不会枚举 USB Serial/JTAG CDC 端口。
- 构建固件需要 ESP-IDF 5.5.3，环境详见仓库的环境配置文档。
- macOS 13 或更新版本的 Apple Silicon 或 Intel Mac，带 Xcode 命令行工具、`clang`、
  `make` 和本机 macOS SDK。
未经明确同意，不要刷写设备。下面的步骤把构建、安装和刷写分开，不会隐含执行刷写。

## 1. 构建并验证固件

固件仅使用 USB Serial/JTAG CDC：

```bash
cd /path/to/ai-passport
source /path/to/esp-idf-v5.5.3/export.sh
./tools/validate.sh --static
./tools/validate.sh --firmware
```

`validate.sh --firmware` 会在隔离目录中进行 ESP-IDF 5.5.3 构建，合并 bootloader、
分区表和应用，验证配置布局，并把验证过的镜像复制到
`build/FoloToy-AI-Passport-full.bin`。它不会刷写设备。

它发送 16 kHz、16 位、单声道 PCM。正常输出是同一个合并镜像：

```text
build/FoloToy-AI-Passport-full.bin
```

设备直接启动到这一条 USB-C 麦克风传输。

## 2. 构建并验证 Mac 端

在仓库根目录：

```bash
make -C mac build
make -C mac test
make -C mac verify
```

`make build` 用 Apple SDK 工具编译通用 x86_64/arm64 的 Audio Server 插件包和辅助
程序，做 ad-hoc 签名。产物：

```text
mac/build/AI Passport Microphone.driver
mac/build/ai-passport-mic-helper
```

`make test` 在启用 sanitizer 的情况下运行码流解析与重采样主机测试。`make verify`
检查 plist、签名、Mach-O 架构和链接框架。这些检查不会加载驱动或采集音频。

## 3. 安装 Mac 替代软件

安装脚本需要你明确执行：

```bash
mac/scripts/install.sh
```

它会用明确的 `sudo` 提示，把驱动及其 ad-hoc 签名安装到 Apple 文档指定的
`/Library/Audio/Plug-Ins/HAL`，把辅助程序复制到用户的 Application Support 目录，
并加载用户 LaunchAgent，让辅助程序登录后等待设备。它不改变默认音频设备，也不重启
`coreaudiod`。

安装后，请自行执行安装脚本提示的命令：

```bash
sudo killall coreaudiod
```

Core Audio 会自动重启并重新加载插件。如果音频中断会影响正在进行的通话或录音，请先
结束这些应用。若重启后设备仍未出现，请注销/重新登录或重启。请用[恢复教程](recovery.zh_CN.md)
中对应的卸载脚本同时移除系统级驱动（需要管理员同意）和用户级辅助程序文件。

安装不包含独立的图形界面应用。辅助程序是后台命令行进程。安装后可检查：

```bash
launchctl print "gui/$(id -u)/com.aipassport.microphone.helper"
log show --last 2m --predicate 'process == "ai-passport-mic-helper"' --style compact
```

LaunchAgent 标签是 `com.aipassport.microphone.helper`。默认辅助程序命令使用
`--uid com.aipassport.microphone.receiver`，并自动发现 `/dev/cu.usbmodem*` 或
`/dev/cu.usbserial*`。

## 4. 仅在明确同意后刷写

先只读地识别 Passport 端口：

```bash
ls /dev/cu.usbmodem* /dev/cu.usbserial*
```

本机观察到 Passport 是 Espressif 的 `USB JTAG_serial debug unit`，厂商 `0x303A`、
产品 `0x1001`，端口为 `/dev/cu.usbmodem21201`。重新连接后请重新确认，不要假设编号
永远不变。

仅在明确同意刷写指定的固件构建后：

```bash
source /path/to/esp-idf-v5.5.3/export.sh
esptool.py --chip esp32c3 --port /dev/cu.usbmodem21201 --baud 460800 \
  write_flash 0x0 build/FoloToy-AI-Passport-full.bin
```

该命令从 `0x0` 写入合并镜像，可能重置 NVS。如果设备现有状态重要，请在写入前按
[恢复教程](recovery.zh_CN.md) 保存可选的精确备份。本流程不包含整片擦除。

## 5. 启动并选择输入

1. 用支持数据的 USB-C 线把 AI Passport 接到 Mac mini。
2. 设备直接启动到 USB-C。确认 Passport 界面显示 `Microphone` 和 `WIRED USB-C MIC`。
3. 确认 Passport 显示从 `READY` 变为 `LINKED`，辅助程序运行时变为 `LIVE`。
4. 打开 **系统设置 → 声音 → 输入**，选择 **AI Passport Microphone**。
5. 对着设备说话并观察状态卡片内的发光电平条。只有设备未静音且 Mac 正在收音频时，
   电平条才应变化。
6. 在 ChatGPT、微信、Safari、FaceTime 或其它麦克风应用中，授予该应用麦克风权限，
   并把输入选为 **AI Passport Microphone**。浏览器页面还需要站点级麦克风权限。

点击 `OK` 可静音/取消静音。按住 `OK` 约半秒可让 Siri 出现：设备会通过 USB 发送
一次 `event=siri` 状态帧，正在运行的辅助程序随后打开系统 Siri 助手
（`com.apple.Siri`）——与菜单栏或快捷键唤出的“嘿 Siri”是同一个界面。在中国大陆
macOS 27.3 环境中，这个传统 Siri 界面就是当前可用的 Apple 智能 Siri 入口；不会
打开另一个 Siri AI 应用（`com.apple.campo`）。这需要辅助程序正在运行、Mac 已解锁
且已设置好 Siri，不需要辅助功能权限。长按会抑制单击事件，不会改变静音状态。

辅助程序不会自动把虚拟设备设为系统默认。请在应用或系统设置中手动选择。如果看不到
输入，先确认安装后重启过 `coreaudiod`，并确认辅助程序正在读取预期串口。

## 6. 显示与按键

新界面不是仓库的硬件测试菜单。

| 元素 | 含义 |
| --- | --- |
| `Microphone` / `WIRED USB-C MIC` | 界面标明唯一的 USB 有线麦克风。 |
| `MIC STATUS` | 半透明暖橙玻璃状态卡片的标题。 |
| `READY` / `CONNECT USB-C TO MAC` | 固件在等待辅助程序会话。 |
| `LINKED` / `STARTING STREAM...` | USB 握手已完成。 |
| `LIVE` / `STREAMING TO MAC` | 正在通过 USB 发送音频帧。 |
| `16 kHz` | 采集到线上的 PCM 采样率。 |
| `MUTED` / `MIC PAUSED / SILENT` | 点击了 OK；仍按正常节奏发送零 PCM。 |
| `ERROR` / `AUDIO PATH UNAVAILABLE` | 音频、按键或 USB 驱动初始化失败。 |
| 琥珀色电平条 | 已平滑的采集 RMS 电平显示。 |
| `HOLD OK  /  ASK SIRI` | 按住实体 OK 键约 0.5 秒呼出 Siri。 |
| `TAP OK  /  MUTE` | 点击实体 OK 键切换静音。 |
| `NO RECORDING SAVED` | 应用没有音频文件或持久 PCM 路径。 |

只有 `OK` 有动作：点击切换静音，长按呼出 Siri。CW2017 返回有效百分比时显示电量；
显示 `--` 只表示可选的电量测量不可用，不表示麦克风路径失败。

## 7. 为社区投稿截图

固件响应官方 `FAP_SCREENSHOT_V1` 串口请求（240×320 RGB565LE），AI Passport 发布工具
可据此生成最新屏幕截图。USB 端口与麦克风流共用：截图时先停止辅助程序，完成后再
恢复。停止辅助程序后还要确保残留流已停止。

```bash
launchctl bootout "gui/$(id -u)/com.aipassport.microphone.helper"
python3 tools/stop_mic_stream.py --port /dev/cu.usbmodemXXXX
python3 /path/to/folotoy-ai-passport-publisher/scripts/publisher.py \
  capture-screen --port /dev/cu.usbmodemXXXX --output ai-passport-screen.png
launchctl bootstrap "gui/$(id -u)" \
  "$HOME/Library/LaunchAgents/com.aipassport.microphone.helper.plist"
```

停止脚本会发送 `STOP\n` 并等待 `streaming=0`。它需要 pyserial（使用装有该库的
Python 环境）。这一步是必要的：`launchctl bootout` 停止辅助程序时，最后一轮音频流
可能仍在继续；这些音频帧会出现在截图头之前，令官方按行解析的截图工具失败。流已经
空闲时运行该脚本也无害。

生成的 PNG 和相邻的 `.fap-capture.json` 回执可证明截图。STOP 后链路处于 `READY`，
界面显示 `LINKED / STARTING STREAM...`；没有辅助程序的全新启动则显示
`READY / CONNECT USB-C TO MAC`。辅助程序停止时这两种情况都正常。公开使用前请检查
图片没有个人信息。回执有效期 24 小时，过期后重新截图。社区发布资料包包含准备好的
文案和素材引用。

## 8. 隐私与资源边界

- 该应用不使用文件系统录音、NVS 录音、Wi-Fi、云 SDK、语音识别、AI、转写或文字输出。
- 音频只存在 RAM：I2S DMA、640 字节 USB PCM 帧、4096 字节 USB TX 环形缓冲，或辅助
  程序有界的堆/环形缓冲。断电或拔掉 USB 后音频被丢弃。
- 辅助程序不写音频文件，也不发送网络数据。它只统计 sequence 跳变和 overrun；这些
  计数不是音频。
- ESP32-C3 内部 RAM 有限且无 PSRAM。显示 UI 与 LVGL、I2S DMA、USB 环形缓冲和应用
  缓冲会共同竞争内存；不在此版本添加更长缓存。
- USB 使用 16 kHz 单声道 16 位 PCM，持续 32,000 字节/秒。实测结果与剩余限制见测试
  报告。

## 9. 常见故障

| 现象 | 检查 |
| --- | --- |
| Mac 一直不出现端口 | 换数据线、重连并确认 Passport 已供电；仅充电线只供电。 |
| 有端口但辅助程序报 `HELLO/INFO probe failed` | 等待固件启动，关闭其它占用串口的程序，并用 `--port` 明确指定端口。辅助程序必须看到协议信息帧。 |
| 不出现 `AI Passport Microphone` | 安装后重启 Core Audio（`sudo killall coreaudiod`）或注销/重新登录；检查驱动包位置与 LaunchAgent。 |
| 显示 `ERROR` | 结合显示状态检查音频 BSP 和按键初始化；只有再次获得同意后才重建或重刷。 |
| 显示 `LIVE` 但电平不动 | 检查系统设置里选中的输入、应用的麦克风权限，以及设备是否静音。 |
| 某个应用没有声音 | 给该应用麦克风权限，并在其内部选择虚拟输入；Safari 还需要站点权限。 |
| 拔线后音频停止 | 重新连接后，辅助程序发送 `HELLO`、验证 `INFO`、发送 `START` 并清空环形缓冲；不会重放旧 PCM。 |
| 长按 OK 没有打开 Siri | 确认辅助程序和匹配固件都在运行且 Mac 已解锁，并在 Mac 上先正常测试一次 Siri。 |

完整帧格式见[协议](protocol.zh_CN.md)，恢复固件或卸载 Mac 软件见
[恢复教程](recovery.zh_CN.md)。
