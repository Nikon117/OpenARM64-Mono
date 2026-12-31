// SPDX-License-Identifier: GPL-3.0-or-later
#include "player.h"
#include <dirent.h>
#include <limits.h>
#include <pthread.h>
#include <strings.h>
#include <unistd.h>
#include <sys/stat.h>
#include <errno.h>

extern void mono_unity_set_data_dir(const char *);
extern void mono_unity_install_unitytls_interface(void *);
extern void mono_set_find_plugin_callback(const char *(*)(const char *));
extern void mono_unity_runtime_set_main_args(int, const char **);
extern char *mono_get_runtime_build_info(void);
extern void *mono_unity_alloc(size_t);
extern void mono_unity_g_free(void *);
extern void oam_register_calls(void);
extern void oam_free_calls(void);
extern void oam_debug_init(void);
MonoDomain *player_domain;
static char managed[PATH_MAX], data[PATH_MAX];
static int argc_saved;
static const char **argv_saved;
static void (*logger)(const char *);
// The host serializes startup, registration and shutdown on its main thread.
// A Mono domain cannot be safely restarted after mono_jit_cleanup.
static enum { COLD, STARTING, READY, FAILED, STOPPED } phase;
static char cache[PATH_MAX];

static void save_path(char *dest, const char *path) {
    if (!path || path[0] != '/' || strlen(path) >= PATH_MAX) {
        *dest = 0;
        return;
    }
    strcpy(dest, path);
}

static void log_record(const char *domain, const char *level, const char *message, mono_bool fatal,
                       void *user) {
    __android_log_print(fatal ? ANDROID_LOG_FATAL : ANDROID_LOG_INFO, "OpenARM64.Mono", "%s %s %s",
                        domain ? domain : "Mono", level ? level : "", message ? message : "");
}
static void print_record(const char *msg, mono_bool out) {
    if (logger)
        logger(msg);
    else
        INFO("%s", msg);
}
void API(register_log_callback)(void (*cb)(const char *)) {
    logger = cb;
}
void API(set_find_plugin_callback)(const char *(*find)(const char *)) {
    mono_set_find_plugin_callback(find);
}
void API(unity_install_unitytls_interface)(void *api) {
    mono_unity_install_unitytls_interface(api);
}
static void free_args(int count, const char **args) {
    for (int i = 0; i < count; ++i)
        free((void *)args[i]);
    free(args);
}

void API(set_commandline_arguments)(int count, const char **args, const char *dir) {
    if (count <= 0 || !args)
        return;
    const char **copy = calloc((size_t)count + 1, sizeof(*copy));
    if (!copy) {
        ERROR("Cannot allocate argv");
        return;
    }
    for (int i = 0; i < count; ++i) {
        copy[i] = strdup(args[i] ? args[i] : "");
        if (!copy[i]) {
            free_args(i, copy);
            ERROR("Cannot copy argv");
            return;
        }
    }
    free_args(argc_saved, argv_saved);
    argc_saved = count;
    argv_saved = copy;
    if (player_domain)
        mono_unity_runtime_set_main_args(argc_saved, argv_saved);
}
// A player may supply an APK resource path. The embedding host can override
// both directories with ordinary filesystem paths before il2cpp_init.
void API(set_data_dir)(const char *path) {
    if (phase == COLD)
        save_path(data, path);
}
void API(set_temp_dir)(const char *path) {
    if (phase == COLD)
        save_path(cache, path);
}
void API(set_config_dir)(const char *path) {
    INFO("Player config %s", path);
}
void API(set_config)(const char *path) {
    INFO("Player executable %s", path);
}
void API(set_memory_callbacks)(void *callbacks) {
    // IL2CPP and Mono have different allocator callback structures.
    INFO("Mono uses its own allocator; IL2CPP allocator supplied=%d", callbacks != NULL);
}
void *API(alloc)(size_t n) {
    return mono_unity_alloc(n);
}
void API(free)(void *p) {
    mono_unity_g_free(p);
}
MonoImage *API(get_corlib)(void) {
    return mono_get_corlib();
}
MonoDomain *API(domain_get)(void) {
    return player_domain;
}
void API(shutdown)(void) {
    if (phase == STOPPED)
        return;
    if (player_domain)
        mono_jit_cleanup(player_domain);
    player_domain = NULL;
    phase = STOPPED;
    oam_free_calls();
    free_args(argc_saved, argv_saved);
    argv_saved = NULL;
    argc_saved = 0;
}
static const char *assembly_leaf(const char *path) {
    const char *leaf = path;
    if (path)
        for (const char *p = path; *p; p++)
            if (*p == '/' || *p == '\\')
                leaf = p + 1;
    return leaf;
}

struct lookup {
    const char *leaf;
    size_t length;
    bool extension;
    unsigned rank;
    MonoAssembly *match;
};

// Unity searches the full list for a simple assembly name before trying
// image filenames. With no extension it repeats the lookup for .dll then .exe.
static void consider(struct lookup *q, MonoAssembly *assembly, const char *candidate, bool image) {
    if (!candidate || strncasecmp(q->leaf, candidate, q->length))
        return;
    const char *suffix = candidate + q->length;
    unsigned rank;
    if (!*suffix && (!image || q->extension))
        rank = image ? 1 : 0;
    else if (!q->extension && !strcasecmp(suffix, ".dll"))
        rank = image ? 2 : 1;
    else if (!q->extension && !strcasecmp(suffix, ".exe"))
        rank = image ? 4 : 3;
    else
        return;
    if (rank < q->rank) {
        q->rank = rank;
        q->match = assembly;
    }
}
static void match_assembly(MonoAssembly *assembly, void *ctx) {
    // Mono holds the domain assembly lock here. These getters only read
    // existing metadata. Never load, invoke or publish a TLS snapshot here.
    struct lookup *q = ctx;
    if (!q->rank)
        return;
    MonoAssemblyName *id = mono_assembly_get_name(assembly);
    if (id)
        consider(q, assembly, mono_assembly_name_get_name(id), false);
    MonoImage *image = mono_assembly_get_image(assembly);
    if (image)
        consider(q, assembly, assembly_leaf(mono_image_get_filename(image)), true);
}
MonoAssembly *API(domain_assembly_open)(MonoDomain *d, const char *name) {
    if (!d)
        d = player_domain;
    const char *leaf = assembly_leaf(name);
    if (!d || !leaf || !*leaf)
        return NULL;
    const char *dot = strrchr(leaf, '.');
    bool extension = dot && (!strcasecmp(dot, ".dll") || !strcasecmp(dot, ".exe"));
    struct lookup q = {leaf, strlen(leaf), extension, UINT_MAX, NULL};
    mono_domain_assembly_foreach(d, match_assembly, &q);
    // The domain owns this assembly, including dependencies already loaded by the host.
    if (q.match)
        return q.match;
    if (!*managed)
        return NULL;
    char path[PATH_MAX];
    int n = snprintf(path, sizeof path, "%s/%s%s", managed, leaf, extension ? "" : ".dll");
    if (n < 0 || n >= PATH_MAX)
        return NULL;
    MonoAssembly *value = mono_domain_assembly_open(d, path);
    if (!value)
        ERROR("Open failed: %s", path);
    return value;
}
struct loaded {
    size_t count, capacity;
    MonoAssembly **entries;
    bool failed;
};
static void record(MonoAssembly *assembly, void *ctx) {
    struct loaded *l = ctx;
    if (l->failed)
        return;
    if (l->count + 1 >= l->capacity) {
        size_t capacity = l->capacity ? 2 * l->capacity : 128;
        MonoAssembly **p = realloc(l->entries, capacity * sizeof(MonoAssembly *));
        if (!p) {
            l->failed = true;
            return;
        }
        l->capacity = capacity;
        l->entries = p;
    }
    l->entries[l->count++] = assembly;
    l->entries[l->count] = NULL;
}
static pthread_key_t snapshot;
static pthread_once_t init_snapshot = PTHREAD_ONCE_INIT;
static int key_error;
static void init_key(void) {
    key_error = pthread_key_create(&snapshot, free);
}
MonoAssembly **API(domain_get_assemblies)(MonoDomain *d, size_t *count) {
    if (!count)
        return NULL;
    *count = 0;
    if (!d)
        d = player_domain;
    if (!d)
        return NULL;
    pthread_once(&init_snapshot, init_key);
    if (key_error) {
        ERROR("No assembly snapshot key");
        return NULL;
    }
    struct loaded loaded = {0};
    mono_domain_assembly_foreach(d, record, &loaded);
    void *old = pthread_getspecific(snapshot);
    if (loaded.failed || pthread_setspecific(snapshot, loaded.entries)) {
        ERROR("Could not snapshot assemblies");
        free(loaded.entries);
        return NULL;
    }
    free(old);
    *count = loaded.count;
    return loaded.entries;
}

static int include_dll(const struct dirent *item) {
    const char *s = strrchr(item->d_name, '.');
    return s && strcasecmp(s, ".dll") == 0;
}
static bool directory(const char *path, int mode) {
    struct stat st;
    return path[0] == '/' && stat(path, &st) == 0 && S_ISDIR(st.st_mode) && access(path, mode) == 0;
}

static bool configure_paths(void) {
    const char *explicit_data = getenv("OAM_DATA_DIR");
    const char *explicit_cache = getenv("OAM_CACHE_DIR");
    if (explicit_data)
        save_path(data, explicit_data);
    if (explicit_cache)
        save_path(cache, explicit_cache);
    if (!directory(data, X_OK) || !directory(cache, W_OK | X_OK)) {
        ERROR("Provide an absolute data directory and a writable cache directory");
        return false;
    }
    char corlib[PATH_MAX];
    int length = snprintf(managed, sizeof managed, "%s/Managed", data);
    if (length < 0 || length >= PATH_MAX || !directory(managed, R_OK | X_OK)) {
        ERROR("Missing or unreadable Managed directory");
        return false;
    }
    length = snprintf(corlib, sizeof corlib, "%s/mscorlib.dll", managed);
    struct stat st;
    if (length < 0 || length >= PATH_MAX || stat(corlib, &st) || !S_ISREG(st.st_mode) ||
        access(corlib, R_OK)) {
        ERROR("Missing Managed/mscorlib.dll. Supply the matching Unity JIT profile.");
        return false;
    }
    if (setenv("HOME", cache, 1) || setenv("TMPDIR", cache, 1)) {
        ERROR("Cannot set Mono home and temporary directories");
        return false;
    }
    return true;
}

static bool start_mono(const char *domain) {
    if (!configure_paths())
        return false;
    mono_trace_set_log_handler(log_record, NULL);
    mono_trace_set_print_handler(print_record);
    mono_trace_set_printerr_handler(print_record);
    mono_set_dirs(managed, cache);
    mono_set_assemblies_path(managed);
    mono_unity_set_data_dir(data);
    mono_config_parse(NULL);
    oam_debug_init();
    player_domain = mono_jit_init_version(domain, "v4.0.30319");
    if (!player_domain) {
        ERROR("Mono initialization failed");
        return false;
    }
    mono_thread_set_main(mono_thread_current());
    oam_register_calls();
    mono_domain_set_config(player_domain, managed, "OpenARM64.config");
    // A native Android Activity can start without any command-line arguments.
    if (!argc_saved) {
        const char *argv0 = getprogname();
        if (!argv0 || !*argv0)
            argv0 = domain;
        API(set_commandline_arguments)(1, &argv0, data);
        if (!argc_saved)
            return false;
    } else
        mono_unity_runtime_set_main_args(argc_saved, argv_saved);
    char *build = mono_get_runtime_build_info();
    INFO("Runtime %s", build ? build : "unknown");
    mono_free(build);
    return true;
}

static bool load_managed(void) {
    struct dirent **files = NULL;
    int count = scandir(managed, &files, include_dll, alphasort), errors = 0;
    if (count < 0) {
        ERROR("Cannot enumerate Managed: %s", strerror(errno));
        return false;
    }
    for (int i = 0; i < count; i++) {
        if (!API(domain_assembly_open)(player_domain, files[i]->d_name))
            ++errors;
        free(files[i]);
    }
    free(files);
    INFO("Managed %d assemblies, %d failures", count, errors);
    return count > 0 && !errors;
}

int API(init)(const char *domain) {
    if (phase != COLD)
        return phase == READY;
    phase = STARTING;
    if (!start_mono(domain && *domain ? domain : "OpenARM64") || !load_managed()) {
        phase = FAILED;
        return 0;
    }
    phase = READY;
    return 1;
}
