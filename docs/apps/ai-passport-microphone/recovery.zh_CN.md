<p align="right">
  <strong>简体中文</strong> · <a href="recovery.md">English</a>
</p>

# 原始固件与系统恢复

本教程分为两件事：

1. 恢复本项目开始前 AI Passport 上的精确固件；
2. 移除 Mac 的虚拟输入驱动与辅助程序。

这两个操作都不会自动发生。刷写始终需要用户明确同意。不要把全片擦除当成例行步骤。

## 1. 保存精确恢复点（可选，推荐）

只有在刷写前读回当前 8 MB Flash，才能在以后恢复设备原有的精确固件和设置。本仓库
不要求在刷写前必须做这个备份，但这是恢复设备原有精确状态的唯一办法。

用支持数据的 USB-C 线连接 AI Passport 后：

```bash
source /path/to/esp-idf-v5.5.3/export.sh
ls /dev/cu.usbmodem* /dev/cu.usbserial*
./tools/backup_firmware.sh /dev/cu.usbmodem21201 \
    build/restore/original-8MB.bin
```

把示例端口换成属于 Passport 的端口。该脚本只执行 `read_flash`；它只写 Mac 文件，
不写设备。它还会输出保存文件的 SHA-256。请私有保存该文件，因为它可能包含原应用与
非音频用户数据。

该备份是本板的完整 8 MB 镜像。从偏移 `0x0` 恢复：

```bash
source /path/to/esp-idf-v5.5.3/export.sh
esptool.py --chip esp32c3 --port /dev/cu.usbmodem21201 --baud 460800 \
    write_flash 0x0 build/restore/original-8MB.bin
```

这是一次普通写入，不是擦除整颗芯片。工具报告成功后，断开并重新连接设备；如果原应用
需要额外设置，按其自身说明操作。如果看不到端口，请换一根支持数据的 USB 线，并确认
板子已供电且被枚举。

## 2. 恢复仓库改动前基线

本项目工作位于 `feature/ai-passport-microphone` 分支。`main` 分支仍保留 Git 中的
原始硬件测试基线。改动前构建归档已经校验，并复制到：

```text
build/restore/FoloToy-AI-Passport-baseline-full.bin
```

它的 SHA-256 是：

```text
b4dc02ca9d95a1b3bf1f9f4fbf55c3294e1f9e8c32c4f6ab26e869cc3175bf59
```

在明确同意后，从偏移 `0x0` 写入该合并镜像：

```bash
source /path/to/esp-idf-v5.5.3/export.sh
esptool.py --chip esp32c3 --port /dev/cu.usbmodem21201 --baud 460800 \
    write_flash 0x0 build/restore/FoloToy-AI-Passport-baseline-full.bin
```

这是仓库基线，**不一定等于这台 Passport 出厂时的精确固件**。它也可能重置 NVS 状态；
如果需要保留这些设置，请使用上面的精确备份。

如果要直接从原始源码重建基线、又不改动当前工作树：

```bash
git worktree add ../ai-passport-baseline main
cd ../ai-passport-baseline
source /path/to/esp-idf-v5.5.3/export.sh
./tools/validate.sh --firmware
```

验证后的合并镜像位于该工作树的 `build/FoloToy-AI-Passport-full.bin`。

## 3. 官方 FoloToy 固件

如果没有精确备份，或者不需要仓库基线，可以使用 FoloToy 为本板发布的官方固件：

<https://ai-passport.folotoy.cn/tools/web-flasher/>

请按官方刷写器说明操作，并选择面向 AI Passport ESP32-C3 硬件的固件版本。不要刷入
通用 ESP32-C3 固件或其它板卡的固件。官方版本也可能与本机原来的出厂版本或设置不完全
一致。

## 4. 移除 Mac 辅助程序

要仅卸载 Mac 侧替代软件而不改动 Passport 固件，请使用 `mac/scripts/` 中随附的卸载
脚本。它只删除本项目安装的文件，并停止本项目的 LaunchAgent。驱动位于
`/Library/Audio/Plug-Ins/HAL/AI Passport Microphone.driver`；如果该驱动存在，脚本
会请求管理员权限将其移除。它不会自动重启 `coreaudiod`。

```bash
cd mac
./scripts/uninstall.sh
sudo killall coreaudiod
```

卸载后请自行执行脚本打印的 `sudo killall coreaudiod`。不要删除无关的音频插件或其它
应用的 LaunchAgent。移除并重启 Core Audio 后，`AI Passport Microphone` 不应再出现在
macOS 声音设置中。卸载程序不会生成音频文件，因为辅助程序从不录制麦克风数据。
