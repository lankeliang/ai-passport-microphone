<p align="right">
  <strong>简体中文</strong> · <a href="protocol.md">English</a>
</p>

# 麦克风传输协议

本文定义 AI Passport Microphone 固件与 Mac 辅助程序之间经 USB Serial/JTAG CDC
传输的私有链路。它**不是** USB Audio Class：ESP32-C3 控制器是固定功能设备，因此由
辅助程序与 Audio Server 插件创建系统虚拟输入。

规范实现是 [`components/mic_protocol`](../../../components/mic_protocol/include/mic_protocol.h)
中的纯 C 代码。固件与 Mac 辅助程序必须遵循同一套字节布局。

## 音频格式

| 属性 | 值 |
| --- | --- |
| 采样率 | 16000 Hz |
| 音频编码 | 有符号 16 位小端 PCM，单声道 |
| 每个音频帧的采样数 | 320 |
| 每个音频帧的时长 | 20 ms |
| 每帧载荷字节数 | 640 |
| 每帧线上字节数 | 664（24 字节帧头 + 640 字节 PCM） |
| 持续 PCM 速率 | 32,000 字节/秒 |
| 持续线上速率 | 33,200 字节/秒，不含 USB 传输层自身开销 |

每个音频帧相互独立。`sample_index` 是自上次 `START` 起的绝对采样偏移；每产生一个
音频帧增加 320，并按无符号 32 位回绕。`sequence` 在 `START` 后从零开始，每个音频
帧递增，也在 32 位处回绕。

当实体 OK 点击把设备切到静音时，固件仍按相同时长与节奏产生音频帧，把 PCM 载荷填
零，并置位 `MIC_PROTOCOL_FLAG_SILENT`。这样宿主流不会中断，同时不会发送麦克风内容。

## 字节序与帧头

所有整数字段均为无符号小端，另有说明除外。24 字节帧头如下：

| 偏移 | 长度 | 字段 | 含义 |
| ---: | ---: | --- | --- |
| 0 | 2 | magic | `0xA5 0x5A` |
| 2 | 1 | version | `1` |
| 3 | 1 | type | `1` 音频，`2` 信息，`3` 状态 |
| 4 | 2 | payload_len | 载荷字节数；`1..640` |
| 6 | 4 | sequence | 音频帧计数 |
| 10 | 4 | sample_index | 自 `START` 起的样本偏移 |
| 14 | 4 | sample_rate_hz | `16000` |
| 18 | 1 | channels | `1` |
| 19 | 1 | bits_per_sample | `16` |
| 20 | 2 | flags | bit 0 `SILENT`，bit 1 `OVERRUN`；其余保留 |
| 22 | 2 | crc16 | 覆盖帧头第 0–21 字节，再覆盖载荷的 CRC-16/CCITT-FALSE |

CRC 使用多项式 `0x1021`、初值 `0xFFFF`，不反射、无最终异或。标准向量 `123456789`
得到 `0x29B1`。

音频帧的载荷长度必须为偶数，必须为单声道、16 位采样，且采样率非零。接收方必须拒绝
magic、版本、类型、长度、音频字段或 CRC 无效的帧。它应丢弃一个字节并再次寻找
`0xA5 0x5A` 来重新同步；不能假设一次 USB 读取一定包含完整帧。

## 信息帧与状态帧

类型 `2`（信息）携带逐行 UTF-8 ASCII `key=value`。固件收到 `HELLO` 后回复：

```text
protocol=ai-passport-mic/1
name=AI Passport Microphone
firmware=0.1.0
transport=usb-cdc
sample_rate=16000
channels=1
bits=16
frame_samples=320
frame_bytes=640
```

辅助程序在开始音频流之前必须确认 `protocol=ai-passport-mic/1`、`sample_rate=16000`、
`channels=1` 和 `bits=16`。

类型 `3`（状态）中，`PING` 的回复为 `pong=1\n`；`STATUS` 的回复为：

```text
muted=<0|1>
streaming=<0|1>
sequence=<decimal>
```

固件也可以在实体 OK 按住至少 0.5 秒时主动发送一条类型 `3` 帧，载荷为
`event=siri\n`。它每次长按只发送一次，不改变静音状态或音频流。Mac 辅助程序识别
该行后打开 Siri；这个状态帧可能出现在开始流式传输之前或期间。

所有帧共用帧头和 CRC。`payload_len` 只计算文本载荷的字节数。

## USB CDC 控制通道

固件通过 ESP32-C3 的 USB Serial/JTAG CDC-ACM 端口传输字节流。该端口是串口字节流，
不是标准音频类端点。

主机到设备的命令为以 `\n` 结束的 ASCII 行：

| 命令 | 效果 |
| --- | --- |
| `HELLO` | 请求信息帧 |
| `START` | 把序列号/样本索引重置为零并开始音频帧 |
| `STOP` | 停止音频帧直到下一个 `START` |
| `PING` | 请求包含 `pong=1` 的状态帧 |
| `STATUS` | 请求带静音与流状态的状态帧 |
| `FAP_SCREENSHOT_V1` | 返回一次社区截图响应，格式见下文 |

设备忽略未知命令。Mac 端应把 `/dev/cu.usbmodem*` 或 `/dev/cu.usbserial*` 端口配置为
原始、非阻塞串口流，设置名义 115200 波特率，并仍然搜索帧 magic：启动 ROM 输出或
部分写入可能出现在第一个有效帧之前。对于该 USB CDC 传输，波特率只是名义值。

设备驱动保留 4096 字节 TX 环形缓冲和 256 字节 RX 环形缓冲，并以 320 个采样为一块
读取已打开的 I2S 路径。现有 BSP 的 I2S DMA 有 6 个描述符、每个 240 帧，在 16 kHz
下最多缓存约 90 ms 采集数据。宿主辅助程序必须持续读取；宿主停顿时，固件会丢弃
音频帧并增加 `OVERRUN` 计数，而不是写入存储。

### 社区截图

为配合 AI Passport 社区发布工具，固件对 `FAP_SCREENSHOT_V1` 返回一行 ASCII 头，
紧接着是逐行排列的 RGB565LE 像素：

```text
FAP_SCREENSHOT_V1 <width> <height> RGB565LE <byte_length>\n
<binary payload>
```

本板返回 `240 320 RGB565LE 153600`。每个像素两个字节、小端；载荷是完整的
240×320 屏幕快照（LVGL 的 RGB565 格式）。该请求只读：不会重启、刷写或持久化
任何内容。USB CDC 端口与麦克风流共用，因此运行发布工具的 `capture-screen` 之前
先停止 Mac 辅助程序并发送 `STOP`（确认 `streaming=0`）；完成后恢复辅助程序，让它
通过正常的 INFO/START/PING 握手重新连接。固件收到截图请求时会结束仍在进行的本地
流，但此前已经写出的音频帧仍可能位于截图头之前；官方按行解析的截图工具需要先排空
这些帧。[`tools/stop_mic_stream.py`](../../../tools/stop_mic_stream.py) 负责这一步。

## 连接与丢失行为

`START` 开始新会话。USB 断连或设备重启后，宿主必须清空源缓冲、等待新的信息帧，并向
设备发送 `START`；绝不能重放旧 PCM。设备在 `START` 后先读取并丢弃三个 20 ms 初始
采集块，避免 I2S DMA 队列重放宿主空闲时采集的音频。宿主若错过帧开头，会在下一个
有效 magic 与 CRC 处重新同步。序号缺口计为丢失，不会通过重复旧音频来掩盖。USB
辅助程序在连续 3 秒没有音频帧后也会关闭该会话，重连时重新校验 INFO 并执行
START/PING 屏障。
