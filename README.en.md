# Open ARM64-Mono

[简体中文](README.md) · **English**  |  [Read the technical paper online](docs/paper.en.md) · [技术论文](docs/paper.zh-CN.md) · [Offline PDF](output/pdf/OpenARM64-Mono.pdf)

A reproducible **proof of concept for Unity 2019.4.41f2 and Mono on Android ARM64**. A small native host calls a C# method in a separate DLL through the `il2cpp_*` interface used by Unity Player. The method calls back into native code. The example uses original source and local development tools. It needs no game installation.

We want readers to be able to establish which functions the Player expects, follow a call into Mono and identify what remains the host's responsibility. **Developers integrating another title supply its interfaces, assets and platform layer.** This repository contains the runtime build recipe, bridge, interface profile and minimal experiment.

## Following a call through the bridge

A purely managed DLL contains intermediate language (IL) and metadata. The desktop Player and native plugins need target-platform implementations. On Android ARM64, Mono's just-in-time compiler (JIT) translates compatible IL into instructions for the device. No x86-64 CPU emulation is involved.

```mermaid
sequenceDiagram
    participant H as C host
    participant B as libil2cpp.so
    participant M as Mono JIT
    participant P as RoundTrip.dll
    H->>B: il2cpp_runtime_invoke
    B->>M: mono_runtime_invoke
    M->>P: Transform(20)
    P->>H: Twice(21) via InternalCall
    H-->>P: 42
    P-->>M: Int32
    M-->>B: Boxed 42
    B-->>H: Object*
```

**1. Agree on an entry point.** Unity Player normally initiates the call. In this experiment a small [C host](examples/roundtrip/host.c) plays the caller and links directly to the bridge. The host knows just [21 functions](examples/roundtrip/bridge_api.h) and needs no Mono headers.

```c
const char *name = "RoundTrip.Payload::Twice";
il2cpp_add_internal_call(name, (const void *)twice);
```

**2. Create a runtime domain.** The [startup code](bridge/player.c) reads paths supplied by the host, creates a Mono domain, registers native entry points and preloads managed assemblies. The bridge exposes function names expected by this Player. The [invocation layer](bridge/runtime.c) adapts objects, arguments and exceptions to Mono's calling conventions where required.

**3. Observe the return path.** A static constructor in the [managed payload](examples/roundtrip/Payload.cs) sets `Bias = 1`. The `Twice` method below reaches the C function registered in step 1 via `InternalCall`.

```csharp
public static int Transform(int input)
{
    if (input < 0)
        throw new ArgumentOutOfRangeException("input");
    return Twice(Identity(input + Bias));
}
```

An input of `20` yields `42`. The host retains a strong handle, requests garbage collection and supplies `-1` to check exception propagation. Finally, it passes the original `42` as a boxed argument and obtains `86`. The console displays all three outcomes.

## Results and scope

| Experiment | Observation |
| --- | --- |
| Empty scene | An independent Android ARM64 export yielded the same 222 names as the [versioned profile](profiles/unity-2019.4.41f2-arm64.txt). |
| ARM64 build | The host, bridge and Mono are AArch64 ELF files. Clang's LLVM IR matched across 222 return types and 295 parameter positions at the scalar and pointer level. |
| Standalone execution | An Android 16 x86-64 control exercised raw and boxed calls, a managed exception, collection and two native callbacks. Execution of this standalone sample on ARM64 hardware remains unverified. |
| [OpenKSP](https://github.com/Nikon117/OpenKSP) | The earlier KSP 1.12.5.3190 integration loaded 89 initial assemblies and entered flight on Android ARM64 hardware. It has its own host and asset pipeline. |

Symbol and type checks detect only some differences. Object layout, callback contracts and behavior need separate validation. See the [methods, controls and limits](docs/paper.en.md).

## Reproduce the experiment

### 1. Prepare the tools

| Step | Environment |
| --- | --- |
| Build Mono | Non-root x86-64 Ubuntu user. Tested on Ubuntu 26.04 under WSL 2. The first run downloads and checks SHA-256 digests for the pinned sources and Linux NDK r19c. |
| Build the bridge and host | Windows x64 or Linux x86-64, Python 3.12, Android NDK 27.2.12479018. The 64-bit native target uses Android API 24. |
| Build the example DLL | Unity 2019.4.41f2 Editor for Windows supplies Roslyn, Mono, `unityjit/mscorlib.dll` and IL2CPP headers. |
| Optional empty scene | The same editor with Android Build Support and its SDK, NDK and OpenJDK modules. Verify that the editor starts normally. |
| Run the example | `adb` from Android SDK Platform Tools and an Android device matching the output ABI. |

Clone in PowerShell. Run the remaining commands from the repository root.

```powershell
git clone https://github.com/Nikon117/OpenARM64-Mono.git
Set-Location OpenARM64-Mono
```

### 2. Compile Mono

Install build dependencies in Ubuntu and run the script as a regular user. WSL users can work in the same checkout.

```bash
sudo apt-get install build-essential autoconf automake libtool libtool-bin bison flex gettext pkg-config python3 curl unzip patch
bash runtime/build.sh
```

With dependencies installed, WSL users can run `wsl -d Ubuntu -- bash runtime/build.sh` in PowerShell. If WSL defaults to root, select a regular Linux user. On a separate Linux machine, copy the resulting `.local/runtime/include/` and `.local/runtime/arm64-v8a/` into the same locations in the Windows checkout.

### 3. Build the bridge and example

```powershell
$ndk = 'D:\Android\SDK\ndk\27.2.12479018'
$editor = 'D:\Unity\2019.4.41f2\Editor'
python tools/build.py --ndk $ndk --editor $editor
```

Point `--editor` to the directory containing `Unity.exe`. It enables C# compilation, staging of the class library and AArch64 LLVM IR checks. Omit it for the native build, ELF checks and export comparison alone. Each `out/<abi>/` contains `roundtrip`, `libil2cpp.so`, the Mono libraries and a local `coverage.json` report.

For the x86-64 control, append `--with-control` to **both** `bash runtime/build.sh` in step 2 and `python tools/build.py` in step 3. This adds `out/x86_64/`. Both targets receive the same example DLL.

### 4. Run on Android

Use PowerShell with one connected device. Select a new directory and the build corresponding to the device's primary ABI. Use trusted assemblies built locally. This is a command-line program launched through ADB.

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

A successful run returns 0 and prints the following lines.

```text
raw: 20 -> 42
exception: ArgumentOutOfRangeException
boxed: 42 -> 86
PASS callbacks=2
```

The second line comes from a deliberate negative input. The final value, `86`, shows that the same process can still retrieve the first boxed result and enter managed code again.

### 5. Optional independent interface check

```powershell
python tools/export_reference.py --editor $editor
```

This creates a local project with an empty scene, asks Unity to export an original Android ARM64 library pair and prints a `--reference` argument. Append that argument to the build command in step 3. The comparison reads the original libraries from `out/reference-*/` and leaves them in place.

## Source guide

- The [C host](examples/roundtrip/host.c) and [C# payload](examples/roundtrip/Payload.cs) show the complete round trip.
- Follow the [runtime recipe](runtime/build.sh), [initialization](bridge/player.c), [invocation](bridge/runtime.c) and [GC](bridge/gc.c).
- Inspect the [build and export comparison](tools/build.py) and [type checks](tools/signatures.py).
- The [integration sketch](docs/paper.en.md#adapter) identifies the project-specific work left to a new host.

## License and provenance

Original code and documentation are available under the [GNU GPL version 3 or any later version](LICENSE), identified by [GPL-3.0-or-later](https://spdx.org/licenses/GPL-3.0-or-later.html). This work draws on [OpenKSP](https://github.com/Nikon117/OpenKSP) and the approach explored in [IL2CPP2MONO](https://github.com/MelvinShwuaner/IL2CPP2MONO). See [third-party notices](NOTICE.md) for pinned sources and license information. Users supply their own engine, game content where applicable and locally built binaries.
