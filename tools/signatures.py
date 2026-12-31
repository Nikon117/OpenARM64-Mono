# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare the scalar and pointer types in Clang's AArch64 LLVM IR.

NDK r27 emits opaque pointers. This checks argument order, arity and basic
machine types. It cannot check the pointees, callback prototypes or ownership.
"""

import re
import subprocess


def shapes(ir, keyword, names):
    results = {}
    for line in ir.splitlines():
        if not line.startswith(keyword + " ") or "@il2cpp_" not in line:
            continue
        prefix, call = line.split("@", 1)
        name, args = call.split("(", 1)
        if name not in names:
            continue
        params = args.split(")", 1)[0]
        # A new by-value aggregate or another calling convention needs review.
        types = [prefix.split()[-1]]
        types.extend(slot.split()[0] for slot in params.split(",") if slot.strip())
        if (re.search(r"\b(byval|sret|inalloca|inreg|swiftself|fastcc|coldcc)\b", line) or
                not set(types) <= {"ptr", "void", "i1", "i8", "i16", "i32", "i64"}):
            raise SystemExit(f"Unsupported signature format for {name}")
        if name in results:
            raise SystemExit(f"Duplicate {keyword} for {name}")
        results[name] = types
    missing = names.difference(results)
    if missing:
        raise SystemExit(f"No {keyword} entry for {sorted(missing)}")
    return results


def compare_shapes(clang, editor, headers, sources, names):
    unity = editor.resolve() / "Data/il2cpp/libil2cpp"
    # Taking each address makes Clang emit a declaration even for unused APIs.
    entries = ",\n".join(f"reinterpret_cast<void(*)()>({n})" for n in sorted(names))
    anchor = ('#include "il2cpp-api-types.h"\n#include "il2cpp-api.h"\n'
              'void (*references[])() = {\n' + entries + '\n};\n')
    flags = [clang, "--target=aarch64-linux-android24", "-S", "-emit-llvm", "-O0", "-o", "-"]
    upstream = subprocess.check_output(
        [*flags, "-I" + str(unity), "-x", "c++", "-std=c++14", "-"],
        input=anchor, text=True, encoding="utf8")
    local = "\n".join(subprocess.check_output(
        [*flags, "-std=gnu11", "-I" + str(headers), path], text=True, encoding="utf8")
        for path in sources)
    expected = shapes(upstream, "declare", names)
    measured = shapes(local, "define", names)
    mismatches = [f"{n}: expected {expected[n]}, got {measured[n]}"
                  for n in sorted(names) if expected[n] != measured[n]]
    if mismatches:
        raise SystemExit("AArch64 signature differences\n" + "\n".join(mismatches))
    args = sum(len(value) - 1 for value in measured.values())
    print(f"AArch64 LLVM IR: {len(measured)} return types and {args} argument slots match")
    return {n: measured[n] for n in sorted(names)}
