// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <android/log.h>
#include <mono/jit/jit.h>
#include <mono/metadata/assembly.h>
#include <mono/metadata/appdomain.h>
#include <mono/metadata/attrdefs.h>
#include <mono/metadata/exception.h>
#include <mono/metadata/reflection.h>
#include <mono/metadata/debug-helpers.h>
#include <mono/metadata/mono-config.h>
#include <mono/metadata/threads.h>
#include <mono/utils/mono-logger.h>
#define INFO(...) __android_log_print(ANDROID_LOG_INFO, "OpenARM64.Mono", __VA_ARGS__)
#define ERROR(...) __android_log_print(ANDROID_LOG_ERROR, "OpenARM64.Mono", __VA_ARGS__)

// A direct forwarder is only valid when Mono already provides the operation
// with the expected representation. Write conversions explicitly otherwise.
// SAME1(MonoClass *, object_get_class, MonoObject *) becomes
// MonoClass *il2cpp_object_get_class(MonoObject *a) { return mono_object_get_class(a); }
#define API(name) il2cpp_##name
#define FN0(ret, n, m)                                                                             \
    ret API(n)(void) {                                                                             \
        return m();                                                                                \
    }
#define FN1(ret, n, m, A)                                                                          \
    ret API(n)(A a) {                                                                              \
        return m(a);                                                                               \
    }
#define FN2(ret, n, m, A, B)                                                                       \
    ret API(n)(A a, B b) {                                                                         \
        return m(a, b);                                                                            \
    }
#define FN3(ret, n, m, A, B, C)                                                                    \
    ret API(n)(A a, B b, C c) {                                                                    \
        return m(a, b, c);                                                                         \
    }
#define SAME1(ret, n, A) FN1(ret, n, mono_##n, A)
#define SAME2(ret, n, A, B) FN2(ret, n, mono_##n, A, B)
#define SAME3(ret, n, A, B, C) FN3(ret, n, mono_##n, A, B, C)

// Shared within the bridge only. exports.map hides every non-Player symbol.
extern MonoDomain *player_domain;
extern MonoMethodSignature *oam_signature(MonoMethod *method);
extern bool oam_init_class(MonoClass *klass);
