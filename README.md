# Open ARM64-Mono

**简体中文** · [English](README.en.md)  |  [在线阅读技术论文](docs/paper.zh-CN.md) · [Technical paper](docs/paper.en.md) · [离线版 PDF](output/pdf/OpenARM64-Mono.pdf)

一个可以独立复现的 **Unity 2019.4.41f2 与 Android ARM64 Mono 技术验证**。我们把一个 C# 方法放在单独的 DLL 中，让原生宿主通过 Unity Player 使用的 `il2cpp_*` 接口调用它，再从 C# 回调原生函数。示例只用自写代码和本机工具链，无需安装 KSP。

项目的目标是让后来者能回答三个问题。Player 要调用哪些函数？这些函数如何委托给 Mono？宿主必须承担哪些工作？**其他游戏的接口、资源和平台集成由使用者自行完成。** 本仓库的交付范围是运行库构建方法、桥接源码、接口清单和最小实验。

## 一次调用怎样经过桥接库

纯托管 DLL 保存中间语言（IL）和元数据。桌面 Player 和原生插件需要目标平台的实现。这里用 Android ARM64 版 Mono 的即时编译器（JIT）把兼容的 IL 编译为设备指令，整个过程无需模拟 x86-64 处理器。

```mermaid
sequenceDiagram
    participant H as C 宿主
    participant B as libil2cpp.so
    participant M as Mono JIT
    participant P as RoundTrip.dll
    H->>B: il2cpp_runtime_invoke
    B->>M: mono_runtime_invoke
    M->>P: Transform(20)
    P->>H: Twice(21) via InternalCall
    H-->>P: 42
    P-->>M: Int32
    M-->>B: 装箱的 42
    B-->>H: Object*
```

**第一步，约定入口。** 完整应用由 Unity Player 发起调用。本实验用一个很小的 [C 宿主](examples/roundtrip/host.c) 扮演调用方，直接链接桥接库。宿主只认识 [21 个接口](examples/roundtrip/bridge_api.h)，无需包含 Mono 的头文件。

```c
const char *name = "RoundTrip.Payload::Twice";
il2cpp_add_internal_call(name, (const void *)twice);
```

**第二步，创建运行域。** [启动代码](bridge/player.c) 读取宿主给定的目录，建立 Mono 域，注册原生入口并预载托管程序集。桥提供与当前 Player 一致的函数名。对于需要处理对象、参数或异常的函数，[调用层](bridge/runtime.c) 会按照 Mono 的调用约定转换数据。

**第三步，观察返回值。** [托管方法](examples/roundtrip/Payload.cs) 由静态构造函数设定 `Bias = 1`。下面的 `Twice` 通过 `InternalCall` 调用第一步注册的 C 函数。

```csharp
public static int Transform(int input)
{
    if (input < 0)
        throw new ArgumentOutOfRangeException("input");
    return Twice(Identity(input + Bias));
}
```

传入 `20` 得到 `42`。宿主保存强句柄并请求垃圾回收，再传入 `-1` 检查异常。最后取回原来的 `42` 作为装箱参数再次调用，得到 `86`。这三个结果可以在命令行直接看到。

## 实验结果与适用范围

| 实验 | 已观察到的结果 |
| --- | --- |
| 空场景导出 | 从 Unity Android ARM64 的原始库对独立提取了 222 个接口名，与[版本清单](profiles/unity-2019.4.41f2-arm64.txt)逐项一致。 |
| ARM64 构建 | 宿主、桥和 Mono 均为 AArch64 ELF。Clang 生成的 LLVM IR 中，222 个返回类型和 295 个参数位置的基础类型一致。 |
| 独立执行 | Android 16 x86-64 对照环境中，原始参数调用、异常、回收后装箱调用和两次回调通过。独立示例的 ARM64 真机执行尚待验证。 |
| [OpenKSP](https://github.com/Nikon117/OpenKSP) | 既有 KSP 1.12.5.3190 集成在 Android ARM64 真机上加载 89 个初始程序集并进入飞行场景。该集成有自己的宿主和资源处理流程。 |

名称和基础类型检查只能发现一部分差异。对象布局、回调约定和实际行为还需独立验证。详见[方法、反例与适用范围](docs/paper.zh-CN.md)。

## 复现实验

### 1. 准备工具

| 步骤 | 使用的环境 |
| --- | --- |
| 编译 Mono | x86-64 Ubuntu 普通用户。已在 WSL 2 的 Ubuntu 26.04 上验证。首次运行需联网，脚本校验上游源码及 Linux NDK r19c 的 SHA-256。 |
| 编译桥和宿主 | Windows x64 或 Linux x86-64，Python 3.12，Android NDK 27.2.12479018。目标为 Android API 24 的 64 位原生程序。 |
| 编译示例 DLL | Windows 版 Unity 2019.4.41f2 编辑器提供的 Roslyn、Mono、`unityjit/mscorlib.dll` 和 IL2CPP 头文件。 |
| 可选空场景 | 同版 Unity，含 Android Build Support、配套 SDK、NDK 和 OpenJDK，编辑器须可正常启动。 |
| 执行示例 | Android SDK Platform Tools 的 `adb`，一台与输出架构一致的 Android 设备。 |

在 PowerShell 克隆仓库。下文命令均从仓库根目录执行。

```powershell
git clone https://github.com/Nikon117/OpenARM64-Mono.git
Set-Location OpenARM64-Mono
```

### 2. 编译 Mono

在 Ubuntu 中安装构建依赖，以普通用户运行脚本。WSL 用户可在同一检出目录下操作。

```bash
sudo apt-get install build-essential autoconf automake libtool libtool-bin bison flex gettext pkg-config python3 curl unzip patch
bash runtime/build.sh
```

已备好依赖的 WSL 用户可直接从 PowerShell 运行 `wsl -d Ubuntu -- bash runtime/build.sh`。若 WSL 默认身份是 root，使用普通 Linux 用户。独立 Linux 主机编译时，将生成的 `.local/runtime/include/` 和 `.local/runtime/arm64-v8a/` 复制到 Windows 检出目录的相同位置。

### 3. 构建桥和示例

```powershell
$ndk = 'D:\Android\SDK\ndk\27.2.12479018'
$editor = 'D:\Unity\2019.4.41f2\Editor'
python tools/build.py --ndk $ndk --editor $editor
```

`--editor` 指向包含 `Unity.exe` 的目录。提供此参数会编译 C#、准备类库，并进行 AArch64 LLVM IR 类型检查。省略时只构建原生部分并检查 ELF 和符号。各架构的输出与本地校验记录位于 `out/<abi>/`，包括 `roundtrip`、`libil2cpp.so`、Mono 库和 `coverage.json`。

要复现 x86-64 对照实验，给第二步的 `bash runtime/build.sh` 和第三步的 `python tools/build.py` **都追加** `--with-control`。这会额外生成 `out/x86_64/`，两组输出使用相同的示例 DLL。

### 4. 在 Android 运行

以下命令用于只连接一台设备的 PowerShell 会话。选择全新的测试目录，按设备的主 ABI 选用对应构建。仅执行自己构建、信任的程序集。示例是命令行程序，直接通过 ADB 运行。

```powershell
$abi = (adb shell getprop ro.product.cpu.abi).Trim()
if ($abi -notin 'arm64-v8a','x86_64') { throw 'Unsupported ABI' }
if (!(Test-Path "out/$abi/data/Managed/RoundTrip.dll")) { throw 'Build the managed example for this ABI first' }
$work = '/data/local/tmp/oam-' + [guid]::NewGuid().ToString('N')
adb shell "mkdir $work"
adb push "out/$abi/." "$work/"
adb shell "cd $work && mkdir cache && chmod 700 roundtrip && LD_LIBRARY_PATH=$work ./roundtrip $work/data $work/cache"
if ($LASTEXITCODE) { throw 'See adb logcat -d -s OpenARM64.Mono' }
```

成功时进程返回 0，标准输出应为

```text
raw: 20 -> 42
exception: ArgumentOutOfRangeException
boxed: 42 -> 86
PASS callbacks=2
```

第二行是刻意传入负数的结果。随后的返回值 `86` 表明同一进程仍能取回第一次的装箱结果，并再次进入托管代码。

### 5. 可选的独立接口核对

```powershell
python tools/export_reference.py --editor $editor
```

脚本新建一个局部空场景工程，调用 Unity 导出 Android ARM64 原始库对，并打印 `--reference` 参数。将打印的参数追加到第三步的构建命令。原始库保留在 `out/reference-*/`，只参与读取和比较。

## 从哪里开始读

- [C 宿主](examples/roundtrip/host.c) 和 [C# 负载](examples/roundtrip/Payload.cs) 演示双向调用。
- [运行库配方](runtime/build.sh)、[启动入口](bridge/player.c)、[方法调用](bridge/runtime.c) 和 [GC](bridge/gc.c) 构成核心路径。
- [编译与符号比对](tools/build.py)、[类型检查](tools/signatures.py) 给出可复核的结果。
- [接入示意](docs/paper.zh-CN.md#adapter) 列出后续宿主需要填入的项目相关部分。

## 许可与来源

本项目原创源码和文档按 [GNU GPL 第 3 版或任何后续版本](LICENSE) 发布，标识为 [GPL-3.0-or-later](https://spdx.org/licenses/GPL-3.0-or-later.html)。技术来自 [OpenKSP](https://github.com/Nikon117/OpenKSP)，思路参考 [IL2CPP2MONO](https://github.com/MelvinShwuaner/IL2CPP2MONO)。[第三方说明](NOTICE.md) 列出了上游版本与许可。游戏、引擎、运行库二进制和本地构建产物由使用者自行准备。
