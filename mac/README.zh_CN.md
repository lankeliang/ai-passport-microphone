# AI Passport Microphone for macOS

[English](README.md) | 简体中文

本目录包含 AI Passport 麦克风链路的 macOS 端实现：

- `AI Passport Microphone.driver`：用 C 编写的 AudioServerPlugIn 包，暴露一个
  可见的仅输入虚拟设备 `AI Passport Microphone` 和一个隐藏输出接收设备。
- `ai-passport-mic-helper`：默认读取 USB Serial/JTAG（CDC）分帧流，完成校验和
  重采样，并通过 CoreAudio IOProc 送入该隐藏接收设备。

长按设备 OK 键会发送一次 `event=siri` 状态帧。助手会打开系统 Siri 助手
（`com.apple.Siri`），与菜单栏或快捷键唤出的“嘿 Siri”是同一个界面。在中国大陆
macOS 27.3 环境中，这个传统 Siri 界面就是当前可用的 Apple 智能 Siri 入口；助手
不会打开另一个新一代 Siri AI 应用（`com.apple.campo`）。需要已设置好 Siri 并解锁
Mac。该唤起不需要辅助功能权限。

助手不会写入音频文件、录制到磁盘、访问网络、进行语音识别或更改默认输入/输出
设备。音频只存在于有界的单生产者/单消费者环形缓冲区的内存中。

## 目录结构

| 路径 | 用途 |
| --- | --- |
| `driver/` | AudioServerPlugIn C 源码和 `Info.plist` |
| `src/` | 助手、接收管线、解析器、重采样器、环形缓冲区、串口和 CoreAudio 接收端代码 |
| `tests/` | 针对流解析、重采样、环形缓冲区和接收管线的纯 C 主机测试 |
| `scripts/` | 构建和需明确执行的安装、卸载脚本 |
| `THIRD_PARTY_NOTICES` | 驱动改编所用的 MIT 许可证和上游来源说明 |

助手和测试原样编译现有的 `components/mic_protocol/mic_protocol.c` 及其头文件，
因此分帧、报文头布局和 CRC-16/CCITT-FALSE 校验与固件共用同一份实现。

## 构建和测试

要求：macOS 13 或更新版本，以及带 Apple clang 的 Xcode/Command Line Tools。
构建仅使用已安装的 SDK 和仓库源码，不使用 sudo、不安装任何内容，也不重启
Core Audio。

在仓库根目录执行：

```sh
make -C mac test     # 使用 -Wall -Wextra -Werror 的主机测试，默认启用 ASan/UBSan
make -C mac build    # 通用 x86_64 + arm64 包和助手，ad-hoc 签名
make -C mac verify   # plist、codesign、file/lipo、otool 检查
```

`make -C mac` 会同时构建和测试。输出为：

```text
mac/build/AI Passport Microphone.driver
mac/build/ai-passport-mic-helper
```

可用空格分隔的 `ARCHS=arm64`（或其他架构列表）覆盖默认通用构建。
`scripts/build.sh` 使用 `clang` 和 `-Wall -Wextra -Werror`，链接
`CoreAudio` 与 `CoreFoundation`，并为驱动和助手执行 ad-hoc 签名。生成的文件在
`mac/build/` 下，已被 Git 忽略。

## 不安装直接运行助手

```sh
mac/build/ai-passport-mic-helper --verbose
mac/build/ai-passport-mic-helper --port /dev/cu.usbmodemXXXX --verbose
mac/build/ai-passport-mic-helper --once --port /dev/cu.usbmodemXXXX
```

未指定 `--port` 时，助手会反复尝试第一个可用的 `/dev/cu.usbmodem*` 或
`/dev/cu.usbserial*` 端口，并等待隐藏接收设备出现。`--uid` 可覆盖接收设备 UID
（默认 `com.aipassport.microphone.receiver`）。`--once` 执行一个连接会话后退出：
若没有串口也以成功状态退出。`--verbose` 输出连接事件和每五秒一条长度有界的统计行（帧、缺口、标志、
丢弃、欠载计数）。

助手在收到 SIGINT 或 SIGTERM 时正常退出，尽力发送 `STOP\n`，并且不安装、不卸载
任何内容。

## 安装系统级驱动和用户级助手

仅在决定安装时运行以下命令。构建和测试不会调用这些脚本。

```sh
mac/scripts/install.sh
# 安装脚本只打印下面命令，不会自行执行：
sudo killall coreaudiod
```

安装脚本会复制并 ad-hoc 签名：

| 安装项 | 位置 |
| --- | --- |
| 驱动包 | `/Library/Audio/Plug-Ins/HAL/AI Passport Microphone.driver` |
| 助手 | `~/Library/Application Support/AI Passport Microphone/bin/ai-passport-mic-helper` |
| LaunchAgent | `~/Library/LaunchAgents/com.aipassport.microphone.helper.plist` |

Apple 的 `AudioServerPlugIn.h` 将 `/Library/Audio/Plug-Ins/HAL` 文档化为
AudioServerPlugIn 的安装位置，因此脚本只为该驱动的复制和 ad-hoc 签名提示使用
`sudo`。助手及其 LaunchAgent 保持在当前用户下，不需要 root。构建过程完全不
运行 `sudo`。

随后脚本用 `launchctl bootstrap` 加载 LaunchAgent；该 agent 在加载时启动助手并
保持其存活。助手会同时等待隐藏接收设备和 USB CDC 端口，因此可在重启 Core Audio
之前先启动。安装脚本不重启 `coreaudiod`，也不更改默认音频设备。重启完成后，
在“系统设置 > 声音”或通话应用中选择 `AI Passport Microphone` 作为输入。

停止 LaunchAgent、删除用户文件并删除系统级驱动（如存在则使用 `sudo`）：

```sh
mac/scripts/uninstall.sh
# 卸载脚本只打印下面命令，不会自行执行：
sudo killall coreaudiod
```

这些脚本只把 HAL 驱动安装到系统级路径，不使用 `~/Library/Audio/Plug-Ins/HAL`
路径。构建和测试都不会运行这两个脚本。

## 音频和协议行为

线格式（24 字节小端报文头，后跟载荷）：

- 魔数 `A5 5A`、版本 `1`、类型（`1` 音频、`2` 信息、`3` 状态）、载荷长度、
  序号、样本索引、采样率、声道数、位深、标志，偏移 22 处为 CRC16；
- 音频载荷为 16 kHz、有符号 16 位小端单声道，长度为 0–640 字节的偶数
  （最多 320 个样本，完整帧 20 ms）；
- CRC-16/CCITT-FALSE 覆盖报文头第 0–21 字节和载荷；
- 主机命令是 ASCII 行：`HELLO\n`、`START\n`、`STOP\n`、`PING\n`。

### USB CDC 控制

每次 USB 连接时，助手发送 `HELLO`，等待文本中声明了 `protocol=ai-passport-mic/1`、
`sample_rate=16000`、`channels=1` 和 `bits=16` 全部四项的类型 2 INFO 帧，然后
发送 `START`。它还会发送 `PING` 作为流屏障，在收到 `pong=1` 状态帧前忽略音频；
随后清空已接收的字节，并重置解析器、重采样器和音频环形缓冲区。这样可避免
缓存中的旧 PCM 或重连前的 PCM 到达接收设备。

如果串口仍打开但连续 3 秒没有音频帧，辅助程序会结束该会话并重新扫描串口。重新
连接会重新执行 `HELLO`/INFO 验证和 `START`/`PING` 屏障，而不会停留在静默的旧
会话中。

助手还会检查类型 3 状态文本中的精确一行 `event=siri`。固件在 OK 按住至少 0.5 秒时
发送该行。助手每次事件只打开一次 Siri，不会把它当音频，也不会改变静音。

解析器最多缓存一个最大尺寸帧，拒绝 CRC/格式错误，并每次前进一个字节以在下一个
魔数对处重新同步。序号向前跳号会计数并切断插值历史；overrun 和 silent 标志也
会计数。流式线性插值器对每个 16 kHz USB 输入样本输出三个 48 kHz float32 帧，
缩放系数为 `sample / 32768.0f`。助手在开始播放前等待 960 个新排队的帧
（20 ms），并在清空时重新启用该预缓冲，以吸收传输到达抖动。没有 USB
数据时，环形缓冲区欠载输出静音。断连会清空环形缓冲区并重置状态；重连会重新执行
INFO 校验和流屏障。

## CoreAudio 对象模型

驱动暴露：

| 角色 | 名称 | UID | 格式 | 可见性 |
| --- | --- | --- | --- | --- |
| 输入 | `AI Passport Microphone` | `com.aipassport.microphone` | 48 kHz 单声道 float32 | 可见、仅输入、可设为默认输入 |
| 输出接收端 | `AI Passport Microphone Receiver` | `com.aipassport.microphone.receiver` | 48 kHz 单声道 float32 | 隐藏 |

两个设备都使用传输类型 `virtual`、延迟 0、64 帧安全偏移和 4800 帧零时间戳
周期。可见设备没有输出流，并声明自己可作为默认输入；接收端标记为隐藏且不可作为
默认设备。隐藏 AudioDevice 不会出现在 `kAudioHardwarePropertyDevices` 中；助手
通过 `kAudioHardwarePropertyTranslateUIDToDevice` 转换其 UID 来定位它。

驱动包标识符为 `com.aipassport.microphone.driver`；厂商和包名为 `AI Passport`。
MIT 许可的上游驱动和修改内容见 `THIRD_PARTY_NOTICES`。

## 验证状态和限制

本地主机测试覆盖流解析、重采样、环形缓冲区以及 USB 接收管线（包括流边界切分、
INFO/pong 解析、序号缺口和标志）。本目录已进行的验证包括通用构建、plist 检查、
ad-hoc 签名验证以及 `file`/`lipo`/`otool` 检查。驱动安装、CoreAudio 枚举、真实
USB 采集和静音检查记录在主[测试报告](../docs/apps/ai-passport-microphone/test-report.zh_CN.md)中。
各通话应用中的路由和可听输出仍需单独验收。
