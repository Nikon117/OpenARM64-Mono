// SPDX-License-Identifier: GPL-3.0-or-later
#include "player.h"
#include <mono/metadata/tokentype.h>
#include <mono/metadata/blob.h>
extern int mono_class_is_generic(MonoClass *), mono_class_is_inflated(MonoClass *),
    mono_class_is_blittable(MonoClass *);
extern int mono_unity_class_is_abstract(MonoClass *), mono_unity_class_is_interface(MonoClass *);
extern void mono_class_set_userdata(MonoClass *, void *);
extern int mono_class_get_userdata_offset(void);
extern uint32_t mono_unity_class_get_data_size(MonoClass *);
extern MonoVTable *mono_unity_class_try_get_vtable(MonoDomain *, MonoClass *);
extern void *mono_unity_vtable_get_static_field_data(MonoVTable *);
extern int mono_unity_class_field_is_literal(MonoClassField *);
extern int mono_unity_type_is_static(MonoType *), mono_unity_type_is_pointer_type(MonoType *);
extern void mono_unity_type_get_name_full_chunked(MonoType *, void (*)(void *, void *), void *);
extern int unity_mono_method_is_generic(MonoMethod *), unity_mono_method_is_inflated(MonoMethod *);
extern MonoAssembly **il2cpp_domain_get_assemblies(MonoDomain *, size_t *);
extern uint32_t mono_type_get_attrs(MonoType *);
// MonoTypeNameFormat in class-internals.h of the pinned Unity 2019 fork.
enum { MONO_TYPE_NAME_FORMAT_ASSEMBLY_QUALIFIED = 3 };
extern char *mono_type_get_name_full(MonoType *, int);

SAME1(MonoImage *, assembly_get_image, MonoAssembly *)
SAME1(MonoAssembly *, image_get_assembly, MonoImage *)
SAME1(const char *, image_get_filename, MonoImage *)
const char *API(image_get_name)(MonoImage *i) {
    const char *path = mono_image_get_filename(i);
    const char *base = path ? strrchr(path, '/') : NULL;
    return base ? base + 1 : mono_image_get_name(i);
}
MonoMethod *API(image_get_entry_point)(MonoImage *i) {
    uint32_t token = mono_image_get_entry_point(i);
    return token ? mono_get_method(i, token, NULL) : NULL;
}
// Row 1 is <Module>. IL2CPP indexes the first user type at 0.
size_t API(image_get_class_count)(MonoImage *i) {
    int count = mono_image_get_table_rows(i, MONO_TABLE_TYPEDEF);
    return count > 1 ? (size_t)count - 1 : 0;
}
MonoClass *API(image_get_class)(MonoImage *i, size_t index) {
    return index < API(image_get_class_count)(i)
               ? mono_class_get(i, MONO_TOKEN_TYPE_DEF | (uint32_t)(index + 2))
               : NULL;
}
void API(class_for_each)(void (*visit)(MonoClass *, void *), void *context) {
    size_t count = 0;
    MonoAssembly **list = il2cpp_domain_get_assemblies(mono_domain_get(), &count);
    if (!list || !count)
        return;
    MonoAssembly **copy = malloc(count * sizeof(MonoAssembly *));
    if (!copy) {
        ERROR("Class enumeration allocation failed");
        return;
    }
    memcpy(copy, list, count * sizeof(MonoAssembly *));
    for (size_t j = 0; j < count; j++) {
        MonoImage *image = mono_assembly_get_image(copy[j]);
        size_t length = API(image_get_class_count)(image);
        for (size_t n = 0; n < length; n++) {
            MonoClass *k = API(image_get_class)(image, n);
            if (k)
                visit(k, context);
        }
    }
    free(copy);
}
SAME1(MonoType *, class_enum_basetype, MonoClass *)
SAME1(bool, class_is_generic, MonoClass *)
SAME1(bool, class_is_inflated, MonoClass *)
SAME2(bool, class_is_assignable_from, MonoClass *, MonoClass *)
SAME3(bool, class_is_subclass_of, MonoClass *, MonoClass *, bool)
bool API(class_has_parent)(MonoClass *k, MonoClass *parent) {
    for (; k; k = mono_class_get_parent(k))
        if (k == parent)
            return true;
    return false;
}
FN1(MonoClass *, class_from_il2cpp_type, mono_class_from_mono_type, MonoType *)
SAME3(MonoClass *, class_from_name, MonoImage *, const char *, const char *)
MonoClass *API(class_from_system_type)(MonoReflectionType *o) {
    return o ? mono_class_from_mono_type(mono_reflection_type_get_type(o)) : NULL;
}
SAME1(MonoClass *, class_get_element_class, MonoClass *)
SAME2(MonoEvent *, class_get_events, MonoClass *, void **)
SAME2(MonoClassField *, class_get_fields, MonoClass *, void **)
SAME2(MonoClass *, class_get_nested_types, MonoClass *, void **)
SAME2(MonoClass *, class_get_interfaces, MonoClass *, void **)
SAME2(MonoProperty *, class_get_properties, MonoClass *, void **)
SAME2(MonoProperty *, class_get_property_from_name, MonoClass *, const char *)
SAME2(MonoClassField *, class_get_field_from_name, MonoClass *, const char *)
SAME2(MonoMethod *, class_get_methods, MonoClass *, void **)
MonoMethod *API(class_get_method_from_name)(MonoClass *k, const char *name, int count) {
    for (; k; k = mono_class_get_parent(k)) {
        MonoMethod *result = mono_class_get_method_from_name(k, name, count);
        if (result)
            return result;
    }
    return NULL;
}
SAME1(const char *, class_get_name, MonoClass *)
SAME1(const char *, class_get_namespace, MonoClass *)
SAME1(MonoClass *, class_get_parent, MonoClass *)
FN1(MonoClass *, class_get_declaring_type, mono_class_get_nesting_type, MonoClass *)
SAME1(int32_t, class_instance_size, MonoClass *)
SAME1(size_t, class_num_fields, MonoClass *)
SAME1(bool, class_is_valuetype, MonoClass *)
SAME2(int32_t, class_value_size, MonoClass *, uint32_t *)
SAME1(bool, class_is_blittable, MonoClass *)
SAME1(int, class_get_flags, MonoClass *)
FN1(bool, class_is_abstract, mono_unity_class_is_abstract, MonoClass *)
FN1(bool, class_is_interface, mono_unity_class_is_interface, MonoClass *)
SAME1(int, class_array_element_size, MonoClass *)
FN1(MonoClass *, class_from_type, mono_class_from_mono_type, MonoType *)
SAME1(MonoType *, class_get_type, MonoClass *)
SAME1(uint32_t, class_get_type_token, MonoClass *)
SAME1(bool, class_is_enum, MonoClass *)
SAME1(MonoImage *, class_get_image, MonoClass *)
const char *API(class_get_assemblyname)(MonoClass *k) {
    return mono_assembly_name_get_name(
        mono_assembly_get_name(mono_image_get_assembly(mono_class_get_image(k))));
}
SAME1(int, class_get_rank, MonoClass *)
FN1(uint32_t, class_get_data_size, mono_unity_class_get_data_size, MonoClass *)
void *API(class_get_static_field_data)(MonoClass *k) {
    MonoVTable *v = mono_unity_class_try_get_vtable(mono_domain_get(), k);
    return v ? mono_unity_vtable_get_static_field_data(v) : NULL;
}
SAME2(void, class_set_userdata, MonoClass *, void *)
FN0(int, class_get_userdata_offset, mono_class_get_userdata_offset)

SAME1(int, field_get_flags, MonoClassField *)
SAME1(const char *, field_get_name, MonoClassField *)
SAME1(MonoClass *, field_get_parent, MonoClassField *)
SAME1(size_t, field_get_offset, MonoClassField *)
SAME1(MonoType *, field_get_type, MonoClassField *)
SAME3(void, field_get_value, MonoObject *, MonoClassField *, void *)
MonoObject *API(field_get_value_object)(MonoClassField *field, MonoObject *obj) {
    if (!field) {
        ERROR("Missing field for boxed read");
        return NULL;
    }
    unsigned flags = mono_field_get_flags(field);
    if (flags & MONO_FIELD_ATTR_STATIC) {
        // The unchecked boxed getter asserts on a failed type initializer.
        if (!(flags & MONO_FIELD_ATTR_LITERAL) && !oam_init_class(mono_field_get_parent(field)))
            return NULL;
    } else if (!obj) {
        ERROR("Missing target for field %s", mono_field_get_name(field));
        return NULL;
    }
    return mono_field_get_value_object(mono_domain_get(), field, obj);
}
SAME3(void, field_set_value, MonoObject *, MonoClassField *, void *)
static MonoVTable *field_table(MonoClassField *field) {
    if (!field || !(mono_field_get_flags(field) & MONO_FIELD_ATTR_STATIC)) {
        ERROR("Static field required");
        return NULL;
    }
    MonoClass *klass = mono_field_get_parent(field);
    if (!(mono_field_get_flags(field) & MONO_FIELD_ATTR_LITERAL) && !oam_init_class(klass))
        return NULL;
    MonoVTable *vt = mono_class_vtable(mono_domain_get(), klass);
    if (!vt)
        ERROR("Missing vtable for static field %s.%s", mono_class_get_name(klass),
              mono_field_get_name(field));
    return vt;
}
void API(field_static_get_value)(MonoClassField *f, void *p) {
    if (!p) {
        ERROR("Missing static field destination");
        return;
    }
    MonoVTable *vt = field_table(f);
    if (vt)
        mono_field_static_get_value(vt, f, p);
    else if (f) {
        // This void API has no exception output. Never leave an uninitialized
        // object pointer or stale value in the caller's buffer after a failure.
        int alignment;
        int size = mono_type_size(mono_field_get_type(f), &alignment);
        if (size > 0)
            memset(p, 0, (size_t)size);
    }
}
void API(field_static_set_value)(MonoClassField *f, void *p) {
    if (f && (mono_field_get_flags(f) & MONO_FIELD_ATTR_LITERAL)) {
        ERROR("Cannot assign constant %s", mono_field_get_name(f));
        return;
    }
    MonoVTable *vt = field_table(f);
    if (vt)
        mono_field_static_set_value(vt, f, p);
}
void API(field_set_value_object)(MonoObject *o, MonoClassField *f, MonoObject *value) {
    MonoType *t = mono_field_get_type(f);
    mono_field_set_value(o, f,
                         value && !mono_type_is_reference(t) ? mono_object_unbox(value) : value);
}
FN1(bool, field_is_literal, mono_unity_class_field_is_literal, MonoClassField *)

extern MonoMethodSignature *mono_method_signature_checked(MonoMethod *, MonoError *);
MonoMethodSignature *oam_signature(MonoMethod *m) {
    if (!m)
        return NULL;
    MonoError error;
    MonoMethodSignature *sig = mono_method_signature_checked(m, &error);
    if (!mono_error_ok(&error)) {
        MonoClass *k = mono_method_get_class(m);
        ERROR("Signature %s %s.%s: %s", mono_image_get_name(mono_class_get_image(k)),
              mono_class_get_name(k), mono_method_get_name(m), mono_error_get_message(&error));
        sig = NULL;
    }
    mono_error_cleanup(&error);
    return sig;
}
MonoType *API(method_get_return_type)(MonoMethod *m) {
    MonoMethodSignature *s = oam_signature(m);
    return s ? mono_signature_get_return_type(s) : NULL;
}
FN1(MonoClass *, method_get_declaring_type, mono_method_get_class, MonoMethod *)
SAME1(const char *, method_get_name, MonoMethod *)
MonoMethod *API(method_get_from_reflection)(MonoReflectionMethod *o) {
    // Mono 5.11 RuntimeMethodInfo starts with the object header and a method handle.
    MonoMethod *method = NULL;
    if (o)
        memcpy(&method, (char *)o + sizeof(MonoObject), sizeof method);
    return method;
}
MonoReflectionMethod *API(method_get_object)(MonoMethod *m, MonoClass *k) {
    return mono_method_get_object(mono_domain_get(), m, k);
}
FN1(bool, method_is_generic, unity_mono_method_is_generic, MonoMethod *)
FN1(bool, method_is_inflated, unity_mono_method_is_inflated, MonoMethod *)
bool API(method_is_instance)(MonoMethod *m) {
    MonoMethodSignature *s = oam_signature(m);
    return s && mono_signature_is_instance(s);
}
uint32_t API(method_get_param_count)(MonoMethod *m) {
    MonoMethodSignature *s = oam_signature(m);
    return s ? mono_signature_get_param_count(s) : 0;
}
MonoType *API(method_get_param)(MonoMethod *m, uint32_t idx) {
    MonoMethodSignature *sig = oam_signature(m);
    if (!sig || idx >= mono_signature_get_param_count(sig))
        return NULL;
    void *iter = NULL;
    MonoType *param = NULL;
    for (unsigned n = 0; n <= idx; n++)
        param = mono_signature_get_params(sig, &iter);
    return param;
}
SAME1(MonoClass *, method_get_class, MonoMethod *)
SAME2(uint32_t, method_get_flags, MonoMethod *, uint32_t *)
SAME1(uint32_t, method_get_token, MonoMethod *)
const char *API(method_get_param_name)(MonoMethod *m, uint32_t idx) {
    unsigned count = API(method_get_param_count)(m);
    if (idx >= count)
        return NULL;
    const char **names = calloc(count, sizeof(*names));
    mono_method_get_param_names(m, names);
    const char *result = names[idx];
    free(names);
    return result;
}
SAME1(uint32_t, property_get_flags, MonoProperty *)
SAME1(MonoMethod *, property_get_get_method, MonoProperty *)
SAME1(MonoMethod *, property_get_set_method, MonoProperty *)
SAME1(const char *, property_get_name, MonoProperty *)
SAME1(MonoClass *, property_get_parent, MonoProperty *)

MonoReflectionType *API(type_get_object)(MonoType *t) {
    return mono_type_get_object(mono_domain_get(), t);
}
SAME1(int, type_get_type, MonoType *)
MonoClass *API(type_get_class_or_element_class)(MonoType *t) {
    MonoClass *k = mono_class_from_mono_type(t);
    int kind = mono_type_get_type(t);
    return k && (kind == MONO_TYPE_ARRAY || kind == MONO_TYPE_SZARRAY)
               ? mono_class_get_element_class(k)
               : k;
}
SAME1(char *, type_get_name, MonoType *)
void API(type_get_name_chunked)(MonoType *t, void (*f)(void *, void *), void *p) {
    mono_unity_type_get_name_full_chunked(t, f, p);
}
SAME1(bool, type_is_byref, MonoType *)
SAME1(uint32_t, type_get_attrs, MonoType *)
FN2(bool, type_equals, mono_metadata_type_equal, MonoType *, MonoType *)
char *API(type_get_assembly_qualified_name)(MonoType *t) {
    return mono_type_get_name_full(t, MONO_TYPE_NAME_FORMAT_ASSEMBLY_QUALIFIED);
}
FN1(bool, type_is_static, mono_unity_type_is_static, MonoType *)
FN1(bool, type_is_pointer_type, mono_unity_type_is_pointer_type, MonoType *)

SAME1(MonoCustomAttrInfo *, custom_attrs_from_class, MonoClass *)
SAME1(MonoCustomAttrInfo *, custom_attrs_from_method, MonoMethod *)
bool API(custom_attrs_has_attr)(MonoCustomAttrInfo *attrs, MonoClass *k) {
    return attrs && k && mono_custom_attrs_has_attr(attrs, k);
}
static MonoArray *attributes(MonoCustomAttrInfo *attrs, MonoClass *k) {
    if (!attrs)
        return NULL;
    MonoError error;
    MonoArray *result = mono_custom_attrs_construct_by_type(attrs, k, &error);
    if (!mono_error_ok(&error)) {
        ERROR("Attribute %s: %s", k ? mono_class_get_name(k) : "list",
              mono_error_get_message(&error));
        result = NULL;
    }
    mono_error_cleanup(&error);
    return result;
}
MonoObject *API(custom_attrs_get_attr)(MonoCustomAttrInfo *attrs, MonoClass *k) {
    if (!API(custom_attrs_has_attr)(attrs, k))
        return NULL;
    MonoArray *a = attributes(attrs, k);
    return a && mono_array_length(a) ? mono_array_get(a, MonoObject *, 0) : NULL;
}
MonoArray *API(custom_attrs_construct)(MonoCustomAttrInfo *attrs) {
    return attributes(attrs, NULL);
}
SAME1(void, custom_attrs_free, MonoCustomAttrInfo *)
static bool has(MonoCustomAttrInfo *attrs, MonoClass *klass) {
    if (!attrs)
        return false;
    bool result = mono_custom_attrs_has_attr(attrs, klass);
    mono_custom_attrs_free(attrs);
    return result;
}
bool API(class_has_attribute)(MonoClass *k, MonoClass *attr) {
    return has(mono_custom_attrs_from_class(k), attr);
}
bool API(method_has_attribute)(MonoMethod *m, MonoClass *attr) {
    return has(mono_custom_attrs_from_method(m), attr);
}
bool API(field_has_attribute)(MonoClassField *f, MonoClass *attr) {
    return has(mono_custom_attrs_from_field(mono_field_get_parent(f), f), attr);
}
