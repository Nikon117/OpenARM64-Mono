// SPDX-License-Identifier: GPL-3.0-or-later
#include "bridge_api.h"
#include <stdio.h>
#include <string.h>

// One process, one domain, one thread. The two successful managed calls
// must reach this function. A constant return in the payload cannot pass.
static unsigned callbacks;
static int32_t twice(int32_t value) {
    ++callbacks;
    return (int32_t)((uint32_t)value * 2u);
}

static bool is_type(Object *object, const char *name) {
    if (!object)
        return false;
    Class *type = il2cpp_object_get_class(object);
    return type && !strcmp(il2cpp_class_get_namespace(type), "System") &&
           !strcmp(il2cpp_class_get_name(type), name);
}

static bool is_int(Object *object, int32_t expected) {
    if (!is_type(object, "Int32"))
        return false;
    int32_t *value = il2cpp_object_unbox(object);
    return value && *value == expected;
}

static Method *find_transform(void) {
    Domain *domain = il2cpp_domain_get();
    if (!domain)
        return NULL;
    Assembly *assembly = il2cpp_domain_assembly_open(domain, "RoundTrip");
    if (!assembly || assembly != il2cpp_domain_assembly_open(domain, "RoundTrip.dll"))
        return NULL;
    Image *image = il2cpp_assembly_get_image(assembly);
    Class *type = image ? il2cpp_class_from_name(image, "RoundTrip", "Payload") : NULL;
    return type ? il2cpp_class_get_method_from_name(type, "Transform", 1) : NULL;
}

static bool exercise(Method *method) {
    // Raw invocation. The argument is a pointer to int32 storage.
    int32_t input = 20;
    void *args[] = {&input};
    Object *error = NULL;
    Object *result = il2cpp_runtime_invoke(method, NULL, args, &error);
    if (error || !is_int(result, 42) || callbacks != 1)
        return false;
    puts("raw: 20 -> 42");

    uint32_t handle = il2cpp_gchandle_new(result, false);
    if (!handle)
        return false;
    result = NULL;
    il2cpp_gc_collect(-1);
    bool passed = false;

    // An expected managed exception must stay observable on the C side.
    input = -1;
    result = il2cpp_runtime_invoke(method, NULL, args, &error);
    if (result || !is_type(error, "ArgumentOutOfRangeException") || callbacks != 1)
        goto done;
    puts("exception: ArgumentOutOfRangeException");

    // Reuse the first boxed result after collection and the exception.
    Object *boxed[] = {il2cpp_gchandle_get_target(handle)};
    if (!is_int(boxed[0], 42))
        goto done;
    error = NULL;
    result = il2cpp_runtime_invoke_convert_args(method, NULL, boxed, 1, &error);
    if (error || !is_int(result, 86) || callbacks != 2)
        goto done;
    puts("boxed: 42 -> 86");
    passed = true;

done:
    il2cpp_gchandle_free(handle);
    return passed;
}

int main(int argc, char **argv) {
    if (argc != 1 && argc != 3) {
        fprintf(stderr, "usage: %s [ABSOLUTE_DATA_DIR ABSOLUTE_CACHE_DIR]\n", argv[0]);
        return 2;
    }
    if (argc == 3) {
        il2cpp_set_data_dir(argv[1]);
        il2cpp_set_temp_dir(argv[2]);
    }
    const char *name = "RoundTrip.Payload::Twice";
    il2cpp_add_internal_call(name, (const void *)twice);
    if (!il2cpp_init("RoundTrip")) {
        fprintf(stderr, "FAIL init (see logcat -s OpenARM64.Mono)\n");
        il2cpp_shutdown();
        return 3;
    }
    Method *method = find_transform();
    bool passed = method && il2cpp_resolve_icall(name) == (const void *)twice && exercise(method);
    il2cpp_shutdown();
    if (!passed) {
        fprintf(stderr, "FAIL invocation (native callbacks=%u)\n", callbacks);
        return 4;
    }
    puts("PASS callbacks=2");
    return 0;
}
