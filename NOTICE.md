# 来源与第三方声明 / Provenance and notices

桥接实现和构建配方从 [OpenKSP 2a074f9](https://github.com/Nikon117/OpenKSP/tree/2a074f9988c00396aeb416d2cf7b6c0e060f73f6) 提取。独立实验使用新的宿主与托管示例。项目参考了 [IL2CPP2MONO](https://github.com/MelvinShwuaner/IL2CPP2MONO) 探索的接口思路。原创部分采用 [GPL-3.0-or-later](LICENSE)。

The bridge and runtime recipe derive from [OpenKSP 2a074f9](https://github.com/Nikon117/OpenKSP/tree/2a074f9988c00396aeb416d2cf7b6c0e060f73f6). This experiment supplies its own host and managed example. [IL2CPP2MONO](https://github.com/MelvinShwuaner/IL2CPP2MONO) is a technical reference for the interface approach. Original contributions are licensed under [GPL-3.0-or-later](LICENSE).

## 上游输入 / Upstream inputs

| 依赖 / Component | 版本和许可 / Revision and terms |
| --- | --- |
| Unity Mono | [5c72e251](https://github.com/Unity-Technologies/mono/blob/5c72e2513122ba54eb1dcaef03df123ca1a2809b/LICENSE) |
| BDWGC | [f19e5f4d](https://github.com/Unity-Technologies/bdwgc/blob/f19e5f4d2ad311c6d2c7126e40873714f184890e/README.md) |
| libatomic_ops | [46722271](https://github.com/Unity-Technologies/libatomic_ops/blob/46722271b57ce1dccf8440cd53fe894ed355c282/doc/LICENSING.txt) |

[构建脚本](runtime/build.sh) 获取上游输入，并将许可文件保存在本地的 `.local/runtime/licenses/`。Unity 编辑器、Android 工具、游戏和各第三方组件保留各自许可。仓库中的接口清单只列出函数名。

The [build recipe](runtime/build.sh) fetches upstream inputs and collects license files under `.local/runtime/licenses/`. The Unity Editor, Android tools, games and third-party components retain their own terms. The interface profile lists function names only.

## Mono 补丁上下文 / Mono patch context

The runtime diffs contain context from Mono. The affected upstream sources include the following notices for the ARM64 backend, trampolines and POSIX signal handling.

```text
Copyright 2001-2003 Ximian, Inc.
Copyright 2003-2008 Ximian, Inc.
Copyright 2003-2011 Novell, Inc.
Copyright 2011 Xamarin, Inc.
Copyright 2013 Xamarin, Inc.

Permission is hereby granted, free of charge, to any person obtaining
a copy of this software and associated documentation files (the
"Software"), to deal in the Software without restriction, including
without limitation the rights to use, copy, modify, merge, publish,
distribute, sublicense, and/or sell copies of the Software, and to
permit persons to whom the Software is furnished to do so, subject to
the following conditions:

The above copyright notice and this permission notice shall be
included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND
NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE
LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION
OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION
WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
```
