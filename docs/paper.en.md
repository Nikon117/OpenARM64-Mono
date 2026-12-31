# Running Unity managed code with Mono on Android ARM64

[Project home](../README.en.md) · [简体中文](paper.zh-CN.md) · [Bilingual PDF](../output/pdf/OpenARM64-Mono.pdf)

## 01  Question and findings

**Abstract**  What can be reused when a desktop Unity Mono application moves to a different processor? We isolate one measurable boundary. A native host uses function names understood by the Unity 2019.4.41f2 Player. A bridge delegates to Mono, which loads an independent C# assembly and returns both values and exceptions to the host.

### The unit of portability

A desktop distribution can contain three kinds of code. The desktop Player and native plugins contain machine instructions compiled for a particular operating system and architecture. A purely managed DLL contains Common Intermediate Language (CIL) and metadata. Mono's just-in-time compiler (JIT) can compile compatible IL methods to instructions for the device at run time. The [Unity Mono manual](https://docs.unity3d.com/2019.4/Documentation/Manual/Mono.html) describes this execution model.

We rebuild the native components and stage a single managed DLL for both targets. The ARM64 build executes no desktop x86-64 code. A title distributed only as IL2CPP machine code would need a separate source of managed input. This approach cannot recover the original IL from machine code.

```text
Native host         Bridge              Unity Mono          Managed IL
roundtrip     ->    libil2cpp.so   ->   JIT + BDWGC    ->   Transform
twice         <-    internal call  <-   managed call   <-   Twice
```

### Design principle

Measure the engine interface independently of the runtime and the application's content. An empty scene provides a versioned reference. A two-assembly example exposes the call path. The host decides where data lives and how to handle assets, UI and application logic.

### Findings

The bridge exports every one of the 222 function names observed in the empty-scene build. Their AArch64 scalar and pointer types also matched. The separate call path ran in an Android x86-64 control. Full application evidence on ARM64 comes from the earlier OpenKSP integration. These experiments address interface coverage, call behavior and application integration respectively.

## 02  Measuring the Player interface

### An empty-scene baseline

The [export tool](../tools/export_reference.py) creates an empty scene using a local editor. It selects Android, ARM64 and the IL2CPP backend with engine code stripping disabled. It preserves the original export in a separate directory. The comparison reads `libunity.so` and `libil2cpp.so` from that same export. Readers may also supply their own original pair.

Let `P` denote null-terminated strings matching `il2cpp_[a-z0-9_]+` in the Player, `U` the defined dynamic symbols of the original IL2CPP library, and `B` the defined dynamic symbols of the bridge. We measure `R = P ∩ U` and compare both `R` and `B` with the [profile](../profiles/unity-2019.4.41f2-arm64.txt) by name.

| Set | Result | Interpretation |
| --- | --- | --- |
| P | 222 | Candidate Player names |
| U | 2,199 | All defined dynamic symbols of the original library |
| R | 222 | Every candidate occurred in the original export set |
| B | 222 | Both differences against the profile were empty |

String matching can include dormant paths and miss dynamically constructed names. This set describes one export. Measure again when changing versions, stripping options or platforms.

### A second check on function types

The [type checker](../tools/signatures.py) uses the same NDK Clang to emit AArch64 LLVM IR for editor header declarations and C definitions. It compares each return type and the ordered sequence of parameter types. For `il2cpp_runtime_invoke` the reduced record is

```text
declare   ptr (ptr, ptr, ptr, ptr)
define    ptr (ptr, ptr, ptr, ptr)
```

All 222 return types and 295 argument slots matched. Changing the argument of `il2cpp_gc_collect` from `int` to `int64_t` in a temporary copy produced an `i32` versus `i64` difference. LLVM's `ptr` erases pointee types. Layouts, callback prototypes, ownership and behavior still require validation.

## 03  Building the ARM64 runtime

### Pin both sides of the interface

The [recipe](../runtime/build.sh) pins Unity Mono `5c72e251`, BDWGC `f19e5f4d` and libatomic_ops `46722271`. It checks the SHA-256 of each download, cross-compiles on x86-64 Ubuntu using Android NDK r19c and requires `MONO_CORLIB_VERSION = 1051100001` in the generated configuration.

The bridge and host use NDK 27.2.12479018 targeting `aarch64-linux-android24`. The C# compiler explicitly references the local editor's `unityjit/mscorlib.dll`. The example runs with that same file. A reference assembly with an identical name lacks the runtime implementation. Check the native runtime, class library and engine-specific extensions as a set.

### Four runtime changes

| Source | Mechanism and rationale |
| --- | --- |
| [mini-arm64.c](../runtime/android-arm64-imt.patch) | The interface method table (IMT) trampoline reserves one extra ARM64 instruction for a strict end check. All pointer bits stay intact. |
| [tramp-arm64.c](../runtime/android-arm64-rgctx.patch) | In a generic context trampoline, two full-width immediates can each take four instructions. One final branch brings the budget to 36 bytes. |
| [mini-posix.c](../runtime/android-actions.patch) | Keep host and Mono signal actions separately. Restore the previous handler only when Mono still owns the current action. |
| [w32file-unix.c](../runtime/android-exact-file.patch) | If the OS permits a named lookup but denies directory listing, query a literal path directly. Wildcards retain their enumeration semantics. |

### Outputs

`libmonobdwgc-2.0.so` supplies the JIT and collector. The project compiles the interface implementation as `libil2cpp.so`. The sample host links to the bridge, which links to Mono. The host includes only the [small interface declaration](../examples/roundtrip/bridge_api.h). The original Unity pair serves as a measurement reference. The command-line experiment requires no running Unity Player.

### A direct forwarding case

The [macros](../bridge/player.h) expand the first line below into the function shown beneath it. Both sides need the class of an object. The bridge can pass its incoming Mono object pointer straight through. Boxing, exceptions and differing index conventions require explicit conversions.

```c
SAME1(MonoClass *, object_get_class, MonoObject *)

MonoClass *il2cpp_object_get_class(MonoObject *a) {
    return mono_object_get_class(a);
}
```

## 04  From directories to managed objects

### The host owns the lifecycle

The [entry point](../bridge/player.c) takes ordinary filesystem paths. The host supplies a data root and writable cache before initialization. `OAM_DATA_DIR` and `OAM_CACHE_DIR` override the corresponding settings individually. The data root contains `Managed/mscorlib.dll` and the assemblies to load.

```c
mono_set_dirs(managed, cache);
mono_set_assemblies_path(managed);
mono_unity_set_data_dir(data);
mono_config_parse(NULL);
oam_debug_init();
player_domain = mono_jit_init_version(domain, "v4.0.30319");
```

The version string selects a managed framework profile. The runtime identifies itself as Mono 5.11.0. After creating the domain, the bridge registers the main thread and pending internal calls, then preloads DLLs in sorted order. `il2cpp_init` returns 1 only on success. On failure the caller should clean up and exit.

Serialize setup, initialization and shutdown on the host's main thread. Start a fresh process after `mono_jit_cleanup`, following the [Mono embedding guide](https://www.mono-project.com/docs/advanced/embedding/). The bridge also changes the process-wide `HOME` and `TMPDIR` variables. The host needs exclusive control of this startup sequence.

### Metadata and ownership

[Assembly lookup](../bridge/player.c) searches the domain first. The sample requires `RoundTrip` and `RoundTrip.dll` to resolve to the same assembly. The calling thread owns a temporary snapshot of the assembly list. Its next query replaces that snapshot. Copy the pointer array before nested enumeration.

In the [metadata layer](../bridge/metadata.c), `image_get_class` maps index 0 to TypeDef row 2. Row 1 represents `<Module>`. This explains `index + 2` in the implementation. The [layout walker](../bridge/layout.c) subtracts the boxed header for embedded value types so that the reference bitmap describes actual fields.

The [GC layer](../bridge/gc.c) delegates strong and weak handles and write barriers to Mono. Retain an object across calls with a handle and explicitly release it after use. Reading a managed object as if it had the original IL2CPP field layout would violate this ownership boundary.

## 05  Following a call in both directions

### The first invocation

The [C host](../examples/roundtrip/host.c) registers the native function `twice` under `RoundTrip.Payload::Twice`. For a registration before domain creation, the [bridge](../bridge/runtime.c) keeps the name and address, then calls `mono_add_internal_call` after startup. The host checks that resolving the name yields the same function address.

```c
int32_t input = 20;
void *args[] = {&input};
Object *error = NULL;
Object *result = il2cpp_runtime_invoke(method, NULL, args, &error);
```

The target is static, so the instance is `NULL`. The raw argument points to storage for an `int32_t`. The bridge reads the method signature, checks required slots and delegates to `mono_runtime_invoke`. This interface has no explicit array length. The caller must still provide enough correctly typed storage.

### How managed code returns to C

The static constructor in the [C# source](../examples/roundtrip/Payload.cs) sets `Bias` to 1. The generic `Identity<T>` preserves its argument. `Twice` carries the `InternalCall` attribute and uses the C implementation registered above.

```csharp
public static int Transform(int input)
{
    if (input < 0)
        throw new ArgumentOutOfRangeException("input");
    return Twice(Identity(input + Bias));
}
```

### A handle, an exception and another invocation

| Input | Result at the boundary | Total callbacks |
| --- | --- | --- |
| 20 | Box 42, retain a strong handle and request collection | 1 |
| -1 | Return a null result and the expected managed exception | 1 |
| 42 | Retrieve the first result by handle and invoke with a boxed argument to get 86 | 2 |

The second path uses `il2cpp_runtime_invoke_convert_args`. It checks arity and boxed types, builds a managed array, calls `mono_runtime_invoke_array` and copies arguments back. The host releases the handle on its cleanup path. Success requires the right values, exception type and callback count.

## 06  Experiments and limits of the evidence

### Standalone sample

The build host ran Windows x64 with Ubuntu 26.04 under WSL 2 for cross-compilation. An Android 16 (API 36) x86-64 virtual device executed the native x86-64 control. The seven input files on the device matched the build manifest. Both target directories contained byte-identical copies of `RoundTrip.dll` and `mscorlib.dll`. Two builds in separate directories on the same host and toolchain produced identical bytes for all seven ARM64 files and the verification record.

| Condition | Observation | Inference |
| --- | --- | --- |
| Paths passed to setters | 5/5 passed | The host can choose data and cache locations |
| Paths passed via environment | 5/5 passed | Startup also works without path arguments |
| Four invalid inputs | 4/4 returned 3 | The sample reports initialization failure |
| Fresh valid process after failures | Passed | No rebuild or payload replacement required |
| Static ARM64 build | 222 matched | ELF architecture, names and basic types checked |

Each run used a new process. The [host](../examples/roundtrip/bridge_api.h) calls 21 distinct bridge functions across its successful paths. Invalid inputs covered a missing core library, a relative data path, a malformed DLL and a missing cache directory. Separate checks rejected a same-count symbol substitution, a widened integer parameter and an x86-64 file presented as ARM64.

### The sole game integration case

In an earlier [OpenKSP](https://github.com/Nikon117/OpenKSP) run on physical Android ARM64 hardware, KSP 1.12.5.3190 reported Mono 5.11.0. The initial load recorded 89 assemblies and zero failures. The application went from loading to the main menu, entered flight and returned to the menu. This count covers initial assemblies only. The game handles later mod discovery.

That application has its own startup, assets and platform integration. No ARM64 device was connected for this standalone run. Its on-device ARM64 result remains open. One integration and ten short control runs do not establish compatibility rates, long-term stability or performance for other games.

### Reproduction record

The [build guide](../README.en.md) and `coverage.json` describe exports, type sequences and file digests. The following SHA-256 identifies the interface profile used here.

```text
8e8c96d80adb337b7eddb8ad38a9b1ef8feb064e9f2def32a017f36bfef1bea6
```

<a id="adapter"></a>

## 07  What a new host must supply

### Integration sketch

The following is host-side pseudocode. The methods on `host` are placeholders to implement. They have no corresponding exports in the bridge. The runnable command-line version is in [host.c](../examples/roundtrip/host.c).

```text
paths = host.prepare_local_files()
host.set_environment("OAM_DATA_DIR", paths.data)
host.set_environment("OAM_CACHE_DIR", paths.cache)
host.load_matching_player_and_bridge()
host.run_player_lifecycle()
```

A real Player manages runtime initialization and scene callbacks. Choose a single owner for startup. In the command-line example, C's `main` drives it. In an application, the Player does. Combining both paths in one process risks duplicate initialization or premature shutdown.

| Responsibility | Evidence a new integration should provide |
| --- | --- |
| Engine version and interface | Export a pair with matching platform and settings. Check types, layouts and callbacks. |
| Assemblies and native dependencies | Check class libraries, engine modules, load order and P/Invoke targets. Provide Android ARM64 native plugins. |
| Assets and scenes | Validate serialized objects, bundles, shaders and the first scene. Handle platform-specific formats. |
| Host lifecycle | Check file locations, main thread, pause and resume, exception propagation, object release and process exit. |

### Current limits

This bridge depends on extensions and layouts specific to Unity Mono. Some memory callbacks only record requests. Remote thread stack inspection and some counters are unavailable. The `Managed` directory uses flat preloading. Supply only trusted, compatible DLLs. The host must resolve duplicate names and nonstandard load ordering.

### References

1. [Embedding Mono](https://www.mono-project.com/docs/advanced/embedding/) and the [Unity 2019.4 Mono backend](https://docs.unity3d.com/2019.4/Documentation/Manual/Mono.html).
2. [Android ABIs](https://developer.android.com/ndk/guides/abis) and [Unity Android native plugins](https://docs.unity3d.com/2019.4/Documentation/Manual/AndroidNativePlugins.html).
3. [IL2CPP2MONO](https://github.com/MelvinShwuaner/IL2CPP2MONO), [OpenKSP baseline](https://github.com/Nikon117/OpenKSP/tree/2a074f9988c00396aeb416d2cf7b6c0e060f73f6) and [pinned sources and notices](../NOTICE.md).
