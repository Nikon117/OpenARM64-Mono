// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdbool.h>
#include <stdint.h>

// Only the calls exercised here. This host knows neither Mono headers nor
// the layout of a managed object. All pointers are owned by the runtime.
typedef struct _MonoDomain Domain;
typedef struct _MonoAssembly Assembly;
typedef struct _MonoImage Image;
typedef struct _MonoClass Class;
typedef struct _MonoMethod Method;
typedef struct _MonoObject Object;

void il2cpp_set_data_dir(const char *path);
void il2cpp_set_temp_dir(const char *path);
void il2cpp_add_internal_call(const char *name, const void *method);
const void *il2cpp_resolve_icall(const char *name);
int il2cpp_init(const char *domain);
void il2cpp_shutdown(void);
Domain *il2cpp_domain_get(void);
Assembly *il2cpp_domain_assembly_open(Domain *domain, const char *name);
Image *il2cpp_assembly_get_image(Assembly *assembly);
Class *il2cpp_class_from_name(Image *image, const char *ns, const char *name);
Method *il2cpp_class_get_method_from_name(Class *klass, const char *name, int count);
Object *il2cpp_runtime_invoke(Method *m, void *instance, void **args, Object **error);
Object *il2cpp_runtime_invoke_convert_args(Method *m, void *instance, Object **args, int count,
                                           Object **error);
Class *il2cpp_object_get_class(Object *object);
const char *il2cpp_class_get_name(Class *klass);
const char *il2cpp_class_get_namespace(Class *klass);
void *il2cpp_object_unbox(Object *object);
uint32_t il2cpp_gchandle_new(Object *object, bool pinned);
Object *il2cpp_gchandle_get_target(uint32_t handle);
void il2cpp_gchandle_free(uint32_t handle);
void il2cpp_gc_collect(int generation);
