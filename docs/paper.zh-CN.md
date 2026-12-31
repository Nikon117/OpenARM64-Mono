# 在 Android ARM64 上用 Mono 执行 Unity 托管代码

[项目首页](../README.md) · [English](paper.en.md) · [双语 PDF](../output/pdf/OpenARM64-Mono.pdf)

## 01　研究问题与结论

**摘要**　一个桌面 Unity Mono 项目里，哪些部分能随处理器架构一起更换，哪些部分能直接复用？本文把问题缩小到一个可以测量的边界。让一个原生宿主使用 Unity 2019.4.41f2 Player 认识的函数名，交给 Mono 加载独立的 C# 程序集，再把返回值和异常送回宿主。

### 可迁移的单位

桌面发行版中可以同时存在三类代码。桌面 Player 和原生插件含有针对特定操作系统与指令集编译的机器码。纯托管 DLL 保存通用中间语言（CIL）和元数据。Mono 的即时编译器（JIT）可以在目标设备上把兼容的 IL 方法编译成本机指令。[Unity 的 Mono 说明](https://docs.unity3d.com/2019.4/Documentation/Manual/Mono.html)描述了这一执行模型。

本实验重新编译原生部分，在两个构建目录中放入同一份托管 DLL。ARM64 目标不执行桌面 x86-64 指令。已经编译成机器码的 IL2CPP 程序需要另行提供相应的托管输入，本方法无法从机器码恢复原始 IL。

```text
Native host         Bridge              Unity Mono          Managed IL
roundtrip     ->    libil2cpp.so   ->   JIT + BDWGC    ->   Transform
twice         <-    internal call  <-   managed call   <-   Twice
```

### 项目理念

将引擎接口、运行时实现和项目内容分开验证。保留能从空场景独立测得的版本清单，用一个只有两个程序集的样例说明调用路径。游戏目录、资源策略、界面和玩法由具体宿主决定。

### 结论

在这个固定版本上，空场景测得的 222 个函数名都由桥导出，AArch64 的基础类型检查也全部匹配。独立调用链已在 Android x86-64 对照环境中执行。ARM64 的完整应用证据来自既有 OpenKSP 集成。三个实验分别回答接口覆盖、调用行为和实际集成问题。

## 02　怎样测量 Player 的接口

### 从空场景获得基线

[导出脚本](../tools/export_reference.py)用本机编辑器新建空场景，选择 Android、ARM64 和 IL2CPP 后端，关闭引擎代码裁剪。它把原始导出保留在独立目录中。比较阶段只读取 `libunity.so` 和同次导出的 `libil2cpp.so`。读者也可以向构建器提供自行导出的原始库对。

定义集合 `P` 为 Player 二进制中以零结尾、符合 `il2cpp_[a-z0-9_]+` 的候选名称，`U` 为原始 IL2CPP 库定义的动态符号，`B` 为桥接库定义的动态符号。记录观测集合 `R = P ∩ U`，再将 `R` 和 `B` 分别与[版本清单](../profiles/unity-2019.4.41f2-arm64.txt)逐项比较。

| 观测项 | 本次结果 | 如何解释 |
| --- | --- | --- |
| P | 222 | 原始 Player 中的候选名称 |
| U | 2,199 | 原始库的全部已定义动态符号 |
| R | 222 | 候选名都在原始库中找到 |
| B | 222 | 与清单的双向差集均为空 |

字符串匹配可能包含从未执行的分支，也可能漏掉动态构造的名称。这个集合只描述本次导出。换版本、裁剪设置或平台后，应重新测量。

### 再检查函数类型

[类型检查器](../tools/signatures.py)让同一套 NDK Clang 为编辑器头文件和桥的 C 实现生成 AArch64 LLVM IR。对每个函数，按顺序取返回类型及参数类型。函数 `il2cpp_runtime_invoke` 的记录如下。

```text
declare   ptr (ptr, ptr, ptr, ptr)
define    ptr (ptr, ptr, ptr, ptr)
```

全部 222 个返回类型和 295 个参数位置一致。把临时副本中 `il2cpp_gc_collect` 的参数由 `int` 改为 `int64_t`，检查器报告 `i32` 与 `i64` 不同。LLVM 的 `ptr` 会隐藏指向的类型，因此还要验证对象布局、回调原型、所有权与行为。

## 03　如何生成 ARM64 运行库

### 固定原生和托管两端

[构建配方](../runtime/build.sh)选用 Unity 的 Mono 分支 `5c72e251`、BDWGC `f19e5f4d` 和 libatomic_ops `46722271`。脚本逐个核对下载文件的 SHA-256，在 x86-64 Ubuntu 上通过 Android NDK r19c 交叉编译。它还检查生成配置中的 `MONO_CORLIB_VERSION = 1051100001`。

编译桥和示例宿主使用 Android NDK 27.2.12479018，目标为 `aarch64-linux-android24`。示例的 C# 编译器显式引用本机 Unity 的 `unityjit/mscorlib.dll`，运行时使用同一文件。仅有同名的参考程序集无法提供运行时实现。原生运行库、类库与引擎私有扩展必须作为一组核对。

### 四个运行时差异

| 源文件 | 机制与理由 |
| --- | --- |
| [mini-arm64.c](../runtime/android-arm64-imt.patch) | 接口方法表（IMT）跳板为严格的末尾检查额外预留一条 ARM64 指令。保留指针的完整位模式。 |
| [tramp-arm64.c](../runtime/android-arm64-rgctx.patch) | 泛型上下文（rgctx）跳板的两个全宽立即数各最多需要四条指令，再加一次跳转，预算为 36 字节。 |
| [mini-posix.c](../runtime/android-actions.patch) | 分别记录宿主和 Mono 的信号处理器。退出时仅在当前处理器仍属于 Mono 的情况下恢复原处理器。 |
| [w32file-unix.c](../runtime/android-exact-file.patch) | 当系统允许按名字查找却不允许列目录时，对精确文件名按路径查询。通配符仍使用原来的枚举语义。 |

### 构建产物

`libmonobdwgc-2.0.so` 提供 JIT 和垃圾回收器。`libil2cpp.so` 是本项目编译的接口实现。示例宿主直接依赖桥，桥再依赖 Mono。宿主自身只包含[最小接口声明](../examples/roundtrip/bridge_api.h)。原始 Unity 库对用于测量，命令行实验无须加载 Unity Player。

### 一个可以直接转发的函数

[宏定义](../bridge/player.h)把下列第一行展开成对应的函数。两端都需要取得对象的类型，桥可以把接收到的 Mono 对象指针直接传给 Mono。遇到装箱、异常或索引规则不同时，则需要显式转换。

```c
SAME1(MonoClass *, object_get_class, MonoObject *)

MonoClass *il2cpp_object_get_class(MonoObject *a) {
    return mono_object_get_class(a);
}
```

## 04　从目录到托管对象

### 生命周期由宿主掌握

[启动入口](../bridge/player.c)只接收普通文件系统路径。宿主在初始化前传入数据根目录和可写缓存目录。环境变量 `OAM_DATA_DIR` 与 `OAM_CACHE_DIR` 可分别覆盖对应设置。数据根目录下需要 `Managed/mscorlib.dll` 和待加载程序集。

```c
mono_set_dirs(managed, cache);
mono_set_assemblies_path(managed);
mono_unity_set_data_dir(data);
mono_config_parse(NULL);
oam_debug_init();
player_domain = mono_jit_init_version(domain, "v4.0.30319");
```

这里的版本字符串选择托管框架配置。实际运行库报告的版本为 Mono 5.11.0。建立域后，宿主标记主线程，注册预存的内部调用，按名称排序预载 DLL。全部成功后 `il2cpp_init` 返回 1。启动失败的调用方应完成清理并退出进程。

宿主应在主线程串行配置、初始化及关闭。`mono_jit_cleanup` 之后再次运行时使用新进程，遵循 [Mono 嵌入指南](https://www.mono-project.com/docs/advanced/embedding/)。桥还会修改进程的 `HOME` 与 `TMPDIR`，因此调用方必须独占这段启动流程。

### 元数据与对象所有权

[程序集查询](../bridge/player.c)先搜索域中已有的程序集。示例要求 `RoundTrip` 和 `RoundTrip.dll` 两种写法都返回同一个程序集对象。程序集表的临时数组由查询线程持有，下一次查询会替换它。遍历期间要保留结果时，应先复制指针数组。

在[元数据实现](../bridge/metadata.c)的 `image_get_class` 中，索引 0 对应 TypeDef 表第 2 行。第 1 行是 `<Module>`。这解释了代码中 `index + 2` 的来源。[布局计算](../bridge/layout.c)处理嵌套值类型时会扣除装箱对象头，以便引用位图对应实际字段。

[回收接口](../bridge/gc.c)把强句柄、弱句柄和写屏障交给 Mono。需要跨调用保存对象时，宿主使用句柄，在结束时显式释放。不要将托管对象按原始 IL2CPP 对象的内部字段布局解读。

## 05　追踪一次双向调用

### 第一次调用

[C 宿主](../examples/roundtrip/host.c)把原生函数 `twice` 注册成 `RoundTrip.Payload::Twice`。注册早于域初始化时，[桥](../bridge/runtime.c)会暂存名称和入口地址，待域建立后调用 `mono_add_internal_call`。示例还会核对解析结果就是注册时的函数地址。

```c
int32_t input = 20;
void *args[] = {&input};
Object *error = NULL;
Object *result = il2cpp_runtime_invoke(method, NULL, args, &error);
```

目标是静态方法，因此实例参数为 `NULL`。原始调用传入 `int32_t` 存储的地址。桥先读取方法签名并检查必需的参数槽，再通过 `mono_runtime_invoke` 执行方法。这个入口没有传入数组长度，调用方仍负责提供足量且类型正确的存储。

### 托管方法如何回到 C

[C# 源码](../examples/roundtrip/Payload.cs)的静态构造函数将 `Bias` 设为 1。泛型方法 `Identity<T>` 保留输入值。标有 `InternalCall` 的 `Twice` 交由刚才注册的 C 函数实现。

```csharp
public static int Transform(int input)
{
    if (input < 0)
        throw new ArgumentOutOfRangeException("input");
    return Twice(Identity(input + Bias));
}
```

### 句柄、异常和第二次调用

| 输入 | 跨边界的结果 | 原生回调累计 |
| --- | --- | --- |
| 20 | 得到装箱的 42，保存强句柄并请求回收 | 1 |
| -1 | 返回空结果和指定的托管异常对象 | 1 |
| 42 | 从句柄取回第一次结果，装箱调用得到 86 | 2 |

第二条调用路径是 `il2cpp_runtime_invoke_convert_args`。它验证参数个数和装箱对象，构造托管数组，用 `mono_runtime_invoke_array` 执行，再将参数写回。示例在清理路径释放句柄。只有数值、异常类型和回调次数都吻合时，程序才报告通过。

## 06　实验结果与证据边界

### 独立样例

主机为 Windows x64，Mono 在 WSL 2 的 Ubuntu 26.04 中交叉编译。Android 16（API 36）的 x86-64 虚拟设备运行同架构的原生对照程序。设备上的七个输入文件均与构建清单哈希一致。`RoundTrip.dll` 和 `mscorlib.dll` 在两套输出中逐字节相同。同一主机与工具链在两个独立目录中重建时，7 个 ARM64 输出文件及校验记录均逐字节一致。

| 条件 | 观测 | 可以据此判断 |
| --- | --- | --- |
| 通过设置函数传入路径 | 5/5 次成功 | 数据和缓存参数可以由宿主指定 |
| 通过环境变量传入路径 | 5/5 次成功 | 同一程序可在无路径参数时启动 |
| 四种无效输入 | 4/4 次返回 3 | 初始化遇到这些输入会报告失败 |
| 错误后以有效目录新建进程 | 成功 | 无需重编译或更换负载 |
| ARM64 静态构建 | 222 项匹配 | ELF 架构、符号和基础类型已核对 |

每次执行都新建进程。[示例宿主](../examples/roundtrip/bridge_api.h)的成功路径合计调用 21 个不同的桥接口。四种无效输入分别为缺少核心库、相对数据路径、损坏的 DLL 和不存在的缓存目录。其他反例包括用错误名称替换清单中的一个符号、扩大一个整型参数和把 x86-64 文件标作 ARM64。检查器分别拒绝了三种情况。

### 唯一的游戏集成案例

在此前的 [OpenKSP](https://github.com/Nikon117/OpenKSP) 真机记录中，KSP 1.12.5.3190 在 Android ARM64 上报告 Mono 5.11.0。初始阶段加载 89 个程序集，加载失败数为 0。场景由加载界面进入主菜单，再进入飞行，最后返回主菜单。这个计数只涵盖初始程序集，后续模组发现由游戏负责。

该记录属于原项目的完整应用。它有自己的启动、资源及平台实现。本文的独立示例在本轮没有连接 ARM64 真机，因此它的设备执行结果仍是开放问题。一次集成经历和十次短进程对照都不足以推断其他游戏的兼容率、长时间稳定性或性能。

### 复核材料

[构建步骤](../README.md)和 `coverage.json` 可用于复核导出名、类型序列与文件摘要。可用下面的 SHA-256 确认版本清单。

```text
8e8c96d80adb337b7eddb8ad38a9b1ef8feb064e9f2def32a017f36bfef1bea6
```

<a id="adapter"></a>

## 07　把项目相关工作留给宿主

### 接入示意

下面是宿主一侧的伪代码。`host` 的方法是待实现的占位符，不属于桥的 API。可执行的命令行版本见 [host.c](../examples/roundtrip/host.c)。

```text
paths = host.prepare_local_files()
host.set_environment("OAM_DATA_DIR", paths.data)
host.set_environment("OAM_CACHE_DIR", paths.cache)
host.load_matching_player_and_bridge()
host.run_player_lifecycle()
```

真实 Player 会管理运行时初始化与场景回调。接入时只保留一个初始化者。命令行示例由 C 的 `main` 直接驱动，完整应用由 Player 驱动。把两条启动路径同时接入同一进程可能导致重复初始化或提前释放运行时。

| 待完成的工作 | 接入者应提供的证据 |
| --- | --- |
| 引擎版本与接口 | 在相同版本、平台和构建选项下重新导出库对，核对函数、结构布局和回调。 |
| 程序集与原生依赖 | 核对类库、引擎模块、加载顺序和 P/Invoke 目标，为原生插件准备 Android ARM64 实现。 |
| 资源与场景 | 验证序列化对象、资源包、着色器及首场景，处理平台相关的数据表示。 |
| 宿主生命周期 | 确认文件位置、主线程、暂停与恢复、异常传递、对象释放及进程退出。 |

### 当前实现的限制

这份桥依赖 Unity Mono 的扩展接口及对象布局。部分内存回调仅记录请求，远端线程栈和部分性能计数器不可用。`Managed` 目录采用平面预载策略。宿主应只放入受信任的、兼容的 DLL，并自行处理同名依赖和特殊加载顺序。

### 参考资料

1. [Mono 嵌入接口](https://www.mono-project.com/docs/advanced/embedding/)与 [Unity 2019.4 Mono 后端](https://docs.unity3d.com/2019.4/Documentation/Manual/Mono.html)。
2. [Android ABI](https://developer.android.com/ndk/guides/abis)与 [Unity Android 原生插件](https://docs.unity3d.com/2019.4/Documentation/Manual/AndroidNativePlugins.html)。
3. [IL2CPP2MONO](https://github.com/MelvinShwuaner/IL2CPP2MONO)、[OpenKSP 源码基线](https://github.com/Nikon117/OpenKSP/tree/2a074f9988c00396aeb416d2cf7b6c0e060f73f6)和[固定版本与声明](../NOTICE.md)。
