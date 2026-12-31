// SPDX-License-Identifier: GPL-3.0-or-later
// Unity 2019 Android Player ABI, backed by Unity-Technologies/mono 5c72e251.
#include <android/log.h>
#include <stdbool.h>
#include <stdint.h>
#include <mono/metadata/mono-gc.h>

#define API __attribute__((visibility("default")))
#define DIAG(message)                                                                              \
    __android_log_print(ANDROID_LOG_WARN, "OpenARM64.Mono", "%s: %s", __func__, message)

// These Unity extensions are exported, but omitted from the installed Mono SDK.
typedef struct _LivenessState LivenessState;
typedef struct MonoManagedMemorySnapshot Snapshot;
typedef void (*RegisterObjects)(void **objects, int count, void *context);
typedef void (*WorldChanged)(void);
extern LivenessState *mono_unity_liveness_calculation_begin(MonoClass *, unsigned, RegisterObjects,
                                                            void *, WorldChanged, WorldChanged);
extern void mono_unity_liveness_calculation_from_root(MonoObject *, LivenessState *);
extern void mono_unity_liveness_calculation_from_statics(LivenessState *);
extern void mono_unity_liveness_calculation_end(LivenessState *);
extern Snapshot *mono_unity_capture_memory_snapshot(void);
extern void mono_unity_free_captured_memory_snapshot(Snapshot *);

// unity-utils.c asserts on these calls if the runtime was built with SGen.
extern void mono_unity_gc_disable(void);
extern void mono_unity_gc_enable(void);
extern int mono_unity_gc_is_disabled(void);
extern void mono_unity_gc_heap_foreach(MonoFunc, void *);
extern void mono_unity_gc_handles_foreach_get_target(MonoFunc, void *);
extern void mono_unity_stop_gc_world(void);
extern void mono_unity_start_gc_world(void);

API void il2cpp_gc_collect(int generation) {
    int last = mono_gc_max_generation();
    mono_gc_collect(generation < 0 || generation > last ? last : generation);
}

API int32_t il2cpp_gc_collect_a_little(void) {
    return mono_gc_collect_a_little();
}

API void il2cpp_gc_disable(void) {
    mono_unity_gc_disable();
}

API void il2cpp_gc_enable(void) {
    mono_unity_gc_enable();
}

API bool il2cpp_gc_is_disabled(void) {
    return mono_unity_gc_is_disabled() != 0;
}

API int64_t il2cpp_gc_get_max_time_slice_ns(void) {
    return mono_gc_get_max_time_slice_ns();
}
API bool il2cpp_gc_is_incremental(void) {
    return mono_gc_is_incremental() != 0;
}
API int64_t il2cpp_gc_get_used_size(void) {
    return mono_gc_get_used_size();
}
API int64_t il2cpp_gc_get_heap_size(void) {
    return mono_gc_get_heap_size();
}

API void il2cpp_gc_set_max_time_slice_ns(int64_t ns) {
    mono_gc_set_max_time_slice_ns(ns);
}

API void il2cpp_gc_wbarrier_set_field(MonoObject *owner, void **slot, void *value) {
    // Both Mono barriers perform the write as well as recording the reference.
    if (owner)
        mono_gc_wbarrier_set_field(owner, slot, value);
    else
        mono_gc_wbarrier_generic_store(slot, value);
}

API bool il2cpp_gc_has_strict_wbarriers(void) {
    return mono_gc_is_incremental() != 0;
}

API void il2cpp_gc_set_external_allocation_tracker(void (*tracker)(void *, size_t, int)) {
    if (tracker)
        DIAG("IL2CPP allocation validation callbacks unavailable in Mono");
}

API void il2cpp_gc_set_external_wbarrier_tracker(void (*tracker)(void **)) {
    if (tracker)
        DIAG("IL2CPP write barrier validation callbacks unavailable in Mono");
}

API void il2cpp_gc_foreach_heap(MonoFunc visit, void *context) {
    mono_unity_gc_heap_foreach(visit, context);
}

API uint32_t il2cpp_gchandle_new(MonoObject *obj, bool pinned) {
    return mono_gchandle_new(obj, pinned);
}

API uint32_t il2cpp_gchandle_new_weakref(MonoObject *obj, bool track_resurrection) {
    return mono_gchandle_new_weakref(obj, track_resurrection);
}

API MonoObject *il2cpp_gchandle_get_target(uint32_t id) {
    return id ? mono_gchandle_get_target(id) : NULL;
}

API void il2cpp_gchandle_free(uint32_t id) {
    if (id)
        mono_gchandle_free(id);
}

API void il2cpp_gchandle_foreach_get_target(MonoFunc visit, void *context) {
    mono_unity_gc_handles_foreach_get_target(visit, context);
}

static void no_world_notification(void) {
}

API void il2cpp_stop_gc_world(void) {
    mono_unity_stop_gc_world();
}

API void il2cpp_start_gc_world(void) {
    mono_unity_start_gc_world();
}

API void *il2cpp_unity_liveness_calculation_begin(MonoClass *filter, int count,
                                                  RegisterObjects report, void *context,
                                                  WorldChanged started, WorldChanged stopped) {
    if (!report) {
        DIAG("missing player object registration callback");
        return NULL;
    }
    // The 2019 functions control GC themselves, including temporary resumes
    // when growing the traversal buffers. Do not stop the world twice.
    return mono_unity_liveness_calculation_begin(filter, count > 0 ? (unsigned)count : 0, report,
                                                 context, started ? started : no_world_notification,
                                                 stopped ? stopped : no_world_notification);
}

API void il2cpp_unity_liveness_calculation_from_root(MonoObject *root, void *state) {
    if (!root || !state) {
        DIAG("missing liveness root or state");
        return;
    }
    mono_unity_liveness_calculation_from_root(root, state);
}

API void il2cpp_unity_liveness_calculation_from_statics(void *state) {
    if (!state) {
        DIAG("missing liveness state");
        return;
    }
    mono_unity_liveness_calculation_from_statics(state);
}

API void il2cpp_unity_liveness_calculation_end(void *state) {
    if (state)
        mono_unity_liveness_calculation_end(state);
}

API Snapshot *il2cpp_capture_memory_snapshot(void) {
    return mono_unity_capture_memory_snapshot();
}

API void il2cpp_free_captured_memory_snapshot(Snapshot *snapshot) {
    if (snapshot)
        mono_unity_free_captured_memory_snapshot(snapshot);
}
