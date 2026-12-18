<p align="right">
  <strong>简体中文</strong> · <a href="community-release.md">English</a>
</p>

# AI Passport 社区发布资料包

2026-12-18 为 AI Passport 社区发布工具准备，2026-12-19 完成真机验证并用创作者的
一次性授权提交。首次发布已审核通过；随后提交了一次修复 Mac 分发入口的更新。

| 站点 | 项目 ID | 已发布版本 | 待审核更新 | Slug |
| --- | ---: | ---: | ---: | --- |
| 国内站（`--profile cn`） | 3461 | 8864 | 8867 | `ai-passport-siri` |
| 海外站（`--profile com`） | 189 | 254 | 255 | `ai-passport-microphone-tap-to-mute-hold-fo` |

待审核更新在两站回读均为 `deviceCompatibility: standard`。服务端给国内站分配的
分类为 `productivity`，给海外站分配的分类为 `developer`。海外项目已关联
`originSite: cn`、`originProjectId: 3461`。首次发布已于 2026-12-19（机器审核完成
于 2026-12-18 17:27 UTC）通过；**待审核更新尚未发布**。

**待审核更新中的 Mac 分发修复：** 新版本指向公开源码仓库
`https://github.com/lankeliang/ai-passport-microphone`；其
[v1.0.0 Release](https://github.com/lankeliang/ai-passport-microphone/releases/tag/v1.0.0)
包含 Mac 驱动、辅助程序、安装脚本、固件和说明。使用说明现在会告诉用户从 Releases
下载 Mac 包、运行安装脚本并重启 Core Audio。当前已发布的旧版本在更新过审前仍没有
该下载入口；只靠固件不能提供 macOS 虚拟输入。

准备好的固件是 `build/FoloToy-AI-Passport-full.bin`（合并镜像，SHA-256
`8aa217447523f0f71c00108188b11bcb6efbfb10c06b5a184f0385e722dd9c08`）。它已通过
本地构建与主机门禁，获得该哈希的明确刷写同意，并已在真机验证 USB 音频、暖橙玻璃
UI、短按静音、长按系统 Siri 和 `FAP_SCREENSHOT_V1` 串口截图。Mac 辅助程序现在打开
的是 `com.apple.Siri` 系统 Siri 助手（即“嘿 Siri”/中国大陆 Apple 智能的 Siri
界面），不是单独的 Siri AI 应用。

## 已准备的条目

| 字段 | 准备内容 |
| --- | --- |
| 英文标题 | 见 `community/title-en.txt` |
| 中文标题 | 见 `community/title-zh.txt` |
| 英文简介 | 见 `community/description-en.txt` |
| 中文简介 | 见 `community/description-zh.txt` |
| 英文使用说明 | 见 `community/instructions-en.txt` |
| 中文使用说明 | 见 `community/instructions-zh.txt` |
| 设备兼容模式 | `standard` — 所有操作都不需要体感控制 |
| 建议分类 | `productivity`（服务端会自行分配分类） |
| 源码地址 | 当前 remote 是 `https://gitee.com/FoloToy/ai-passport`，但功能分支尚未推送；只有在公开分支存在后才填写 |
| 标签 | 不添加 — 准备时官方实时标签仅有 `multiplayer` 和 `family`，均不适用 |

中英文简介表达同一种产品体验；英文是按产品文案重写，不是逐字翻译。两段简介都
没有写芯片、总线、编解码、显示控制器或其他实现细节。

### 英文标题

```text
AI Passport Microphone — Tap to Mute, Hold for Siri
```

### 英文简介

```text
Turn your AI Passport into a wired microphone for your Mac. Plug it in, choose AI
Passport Microphone as your input, and talk in meetings, dictation, or chat apps.
Tap OK to mute; hold OK to ask Siri without reaching for the keyboard. The warm
amber glass-style screen shows your connection, input level, and battery, while
audio stays in memory and is never saved.
```

### 中文标题

```text
AI Passport 麦克风：点按静音，长按呼出 Siri
```

### 中文简介

```text
把 AI Passport 变成 Mac 的有线麦克风。接上电脑并选为输入设备，就能在会议、听写或聊天应用里开口说话。点按 OK 静音，长按 OK 直接呼出 Siri，不必再摸键盘。暖橙色玻璃界面显示连接状态、输入电平和电量；声音只留在内存中，不会保存录音。
```

提交用使用说明是 [`community/`](community/) 下独立的文本文件，可用于发布脚本的
`--instructions-zh-file` / `--instructions-en-file`。它们是五条简短的上手步骤，
覆盖 Mac 端准备、选择输入、静音、按住半秒呼出 Siri 和重新连接；更长的
[指南](guide.zh_CN.md)保留为详细手册。

## 图片与截图

| 素材 | 尺寸 | 用途 |
| --- | --- | --- |
| [`device-screen-linked.png`](../../../assets/images/ai-passport-microphone/device-screen-linked.png) | 240 × 320 | 最终固件的**真实串口截图**（旁边带回执） |
| [`cover-zh.png`](../../../assets/images/ai-passport-microphone/cover-zh.png) | 1152 × 1536 | 中文站 3:4 封面 |
| [`cover-en.png`](../../../assets/images/ai-passport-microphone/cover-en.png) | 1152 × 1536 | 英文站 3:4 封面 |
| [`ui-live.png`](../../../assets/images/ai-passport-microphone/ui-live.png) | 720 × 960 | UI 预览：正在传输 |
| [`ui-ready.png`](../../../assets/images/ai-passport-microphone/ui-ready.png) | 720 × 960 | UI 预览：等待 Mac 辅助程序 |
| [`ui-muted.png`](../../../assets/images/ai-passport-microphone/ui-muted.png) | 720 × 960 | UI 预览：已静音 |

封面是原创设计渲染，以新 UI 为主体，采用参考图的深色/暖橙色方向。三张 720 × 960
图是把同一份 LVGL 界面源码在 Mac 主机按 240 × 320 渲染出的 **UI 预览**，不是照片，
也不是串口设备截图；用作可选 `--image` 素材时应标注为插图。真实设备截图
`device-screen-linked.png`（240 × 320，SHA-256 `1e373bb1…`，2026-12-19
01:04:42 +0800 采集）及其 `.fap-capture.json` 回执来自最终固件上的官方
`capture-screen` 命令。它显示在 `STOP` 停止流之后的 `LINKED / STARTING STREAM...`。
回执有效期 24 小时；过期请按指南重新采集。

可发到帖子或聊天里的短介绍：

- English: “I made AI Passport a wired microphone for my Mac. Tap OK to mute,
  hold OK to ask Siri, and a warm glass screen shows the live level. Setup and
  the firmware are in this project.”
- 中文：“我把 AI Passport 做成了 Mac 上有线麦克风：点按 OK 静音，长按 OK 呼出
  Siri，暖橙色玻璃界面会显示实时电平。固件和安装方式都开源。”

## 已完成的校验

本地只读运行了官方 AI Passport 发布脚本（不登录、不上传、不修改）：

```bash
python3 .../folotoy-ai-passport-publisher/scripts/publisher.py validate \
  --firmware build/FoloToy-AI-Passport-full.bin \
  --cover assets/images/ai-passport-microphone/cover-zh.png \
  --screen-capture assets/images/ai-passport-microphone/device-screen-linked.png
```

结果 `ok: true`：固件 774,736 字节，SHA-256 `8aa21744…`，封面 1152 × 1536，3:4，
以及带回执的 240 × 320 真实串口截图。英文封面通过相同校验。三张 UI 预览为
720 × 960，可作为可选 `--image` 插图。

## 提交状态与后续

1. `8aa21744…` 的硬件验收已完成；首次发布已过审，后续更新正在待审核，请勿重复投稿。
   如果截图回执超过 24 小时，按 [指南](guide.zh_CN.md) 的流程重新采集并更新回执。
   绝不能把主机预览说成串口截图。
2. 通过 `projects --profile cn` 和 `projects --profile com` 查看审核状态及审核备注。
3. 源码已公开在 `https://github.com/lankeliang/ai-passport-microphone`；其
   [v1.0.0 Release](https://github.com/lankeliang/ai-passport-microphone/releases/tag/v1.0.0)
   提供 Mac 安装包。
4. 以后更新时使用全新的官方更新授权，重新运行实时 `tags` 命令，并先预览修改内容
   再上传。

实际调用发布脚本时使用 `--device-compatibility standard`；中文站用
`--source-locale zh` 与 `cover-zh.png`；英文站用 `--source-locale en` 与
`cover-en.png` 及英文文本文件。不使用 remix 参数；只有当前实时标签确实适用时才传
`--tag`。
