#ifndef S2CP_IL2CPP_API_H
#define S2CP_IL2CPP_API_H

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <setjmp.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "../common/config.h"
#include "../common/event_director.h"
#include "../common/netcode_policy.h"
#include "../common/protocol.h"
#include "../common/config_schema.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Opaque IL2CPP runtime types */
typedef struct Il2CppDomain    Il2CppDomain;
typedef struct Il2CppAssembly  Il2CppAssembly;
typedef struct Il2CppImage     Il2CppImage;
typedef struct Il2CppClass     Il2CppClass;
typedef struct Il2CppObject    Il2CppObject;
typedef struct Il2CppString    Il2CppString;
typedef struct Il2CppArray     Il2CppArray;
typedef struct Il2CppType      Il2CppType;
typedef struct Il2CppException Il2CppException;
typedef struct Il2CppThread    Il2CppThread;
typedef struct MethodInfo      MethodInfo;
typedef struct FieldInfo       FieldInfo;
typedef uintptr_t              s2cp_gchandle_t;

/* Dynamically resolved GameAssembly.dll IL2CPP C API */
typedef struct s2cp_il2cpp_api {
    HMODULE   game_assembly;
    uintptr_t base_addr;
    bool      ready;

    uint32_t  object_header_size;
    uint32_t  array_header_size;
    uint32_t  array_length_offset;

    Il2CppDomain *(*domain_get)(void);
    const Il2CppAssembly **(*domain_get_assemblies)(const Il2CppDomain *domain, size_t *size);
    const Il2CppImage *(*assembly_get_image)(const Il2CppAssembly *assembly);
    const char *(*image_get_name)(const Il2CppImage *image);

    Il2CppClass *(*class_from_name)(const Il2CppImage *image, const char *namespaze, const char *name);
    const MethodInfo *(*class_get_method_from_name)(Il2CppClass *klass, const char *name, int argsCount);
    const MethodInfo *(*class_get_methods)(Il2CppClass *klass, void **iter);
    FieldInfo *(*class_get_field_from_name)(Il2CppClass *klass, const char *name);
    FieldInfo *(*class_get_fields)(Il2CppClass *klass, void **iter);
    const char *(*class_get_name)(Il2CppClass *klass);
    const char *(*class_get_namespace)(Il2CppClass *klass);
    Il2CppClass *(*class_get_parent)(Il2CppClass *klass);
    bool (*class_is_valuetype)(const Il2CppClass *klass);
    uint32_t (*class_instance_size)(Il2CppClass *klass);

    const char *(*method_get_name)(const MethodInfo *method);
    uint32_t (*method_get_param_count)(const MethodInfo *method);
    const Il2CppType *(*method_get_param)(const MethodInfo *method, uint32_t index);
    char *(*type_get_name)(const Il2CppType *type);
    void (*free)(void *ptr);

    size_t (*field_get_offset)(FieldInfo *field);
    void (*field_get_value)(Il2CppObject *obj, FieldInfo *field, void *value);
    void (*field_set_value)(Il2CppObject *obj, FieldInfo *field, void *value);
    void (*field_static_get_value)(FieldInfo *field, void *value);
    void (*field_static_set_value)(FieldInfo *field, void *value);

    Il2CppObject *(*object_new)(const Il2CppClass *klass);
    Il2CppClass *(*object_get_class)(Il2CppObject *obj);
    uint32_t (*object_header_size_fn)(void);
    void *(*object_unbox)(Il2CppObject *obj);
    Il2CppObject *(*value_box)(Il2CppClass *klass, void *data);

    Il2CppArray *(*array_new)(Il2CppClass *elementTypeInfo, uintptr_t length);
    uint32_t (*array_length)(Il2CppArray *array);
    uint32_t (*array_get_byte_length)(Il2CppArray *array);
    uint32_t (*array_object_header_size_fn)(void);
    uint32_t (*offset_of_array_length_fn)(void);

    Il2CppString *(*string_new)(const char *str);
    const uint16_t *(*string_chars)(Il2CppString *str);
    int32_t (*string_length)(Il2CppString *str);

    Il2CppObject *(*runtime_invoke)(const MethodInfo *method, void *obj, void **params, Il2CppException **exc);
    void (*runtime_object_init)(Il2CppObject *obj);
    void (*format_exception)(const Il2CppException *ex, char *message, int message_size);

    Il2CppThread *(*thread_current)(void);
    Il2CppThread *(*thread_attach)(Il2CppDomain *domain);
    void (*thread_detach)(Il2CppThread *thread);
    bool (*is_vm_thread)(Il2CppThread *thread);

    s2cp_gchandle_t (*gchandle_new)(Il2CppObject *obj, bool pinned);
    Il2CppObject *(*gchandle_get_target)(s2cp_gchandle_t gchandle);
    void (*gchandle_free)(s2cp_gchandle_t gchandle);
} s2cp_il2cpp_api_t;

extern s2cp_il2cpp_api_t g_il2cpp;
extern s2cp_config_t     g_cfg;
extern uint8_t           g_local_platform;
extern uint32_t          g_mod_hash;
extern uint32_t          g_depot_hash;
extern uint32_t          g_game_build;
extern WCHAR             g_mod_dir[MAX_PATH * 2];

/* Logging levels match S2CoopPlus.ini LogLevel (0=Error, 1=Info, 2=Verbose, 3=Debug) */
void s2cp_log_init(const WCHAR *dir_path);
void s2cp_log_flush(void);
void s2cp_log_close(void);
bool s2cp_log_rotated_previous(void);
void s2cp_log(int level, const char *fmt, ...);

/* Monotonic ms clock + platform detection */
uint64_t s2cp_now_ms(void);
uint8_t  s2cp_detect_local_platform(void);

/* VEH guard (MinGW/x86_64-windows-gnu safe replacement for MSVC __try/__except) */
typedef struct s2cp_veh_guard {
    jmp_buf                 jmp;
    struct s2cp_veh_guard  *prev;
    volatile bool           active;
    volatile DWORD          caught_code;
    volatile uintptr_t      caught_addr;
} s2cp_veh_guard_t;

void s2cp_veh_install(void);
void s2cp_veh_uninstall(void);
void s2cp_veh_push(s2cp_veh_guard_t *g);
void s2cp_veh_pop(s2cp_veh_guard_t *g);
uint32_t s2cp_veh_get_fault_count(void);
uint32_t s2cp_il2cpp_get_managed_exc_count(void);

#define S2CP_VEH_TRY(guard_ptr) \
    (s2cp_veh_push(guard_ptr), ((guard_ptr)->active = true), (_setjmp((guard_ptr)->jmp, NULL) == 0))

#define S2CP_VEH_END(guard_ptr) \
    (s2cp_veh_pop(guard_ptr))

/* IL2CPP bridge initialization & reflection helpers */
void s2cp_il2cpp_install_loader_hooks(void);
void s2cp_il2cpp_remove_loader_hooks(void);
bool s2cp_il2cpp_wait_init(uint32_t timeout_ms, volatile LONG *shutting_down);
bool s2cp_il2cpp_init(void);
bool s2cp_il2cpp_wait_assemblies(uint32_t timeout_ms);
void s2cp_il2cpp_detach_current_thread(void);

const Il2CppImage *s2cp_il2cpp_find_image(const char *name);
Il2CppClass *s2cp_il2cpp_find_class(const char *img_name, const char *ns, const char *name);
const MethodInfo *s2cp_il2cpp_find_method(Il2CppClass *klass, const char *name, int param_count);
const MethodInfo *s2cp_il2cpp_find_method_by_param_type(Il2CppClass *klass,
                                                        const char *name,
                                                        int param_count,
                                                        uint32_t param_index,
                                                        const char *type_substr);
void *s2cp_il2cpp_get_method_ptr(const MethodInfo *m);
int32_t s2cp_il2cpp_get_field_offset(Il2CppClass *klass, const char *field_name);
uint64_t s2cp_il2cpp_rva(const void *ptr);
void s2cp_il2cpp_ensure_thread_attached(void);
uint8_t *s2cp_il2cpp_get_array_data(Il2CppArray *arr, uint32_t *out_len);
Il2CppObject *s2cp_il2cpp_invoke_safe(const MethodInfo *method,
                                      void *obj,
                                      void **params,
                                      bool *out_ok);

/* Subsystem hooks (implemented in net_hooks.c and gameplay_hooks.c) */
bool s2cp_net_hooks_install(void);
void s2cp_net_hooks_shutdown(void);
bool s2cp_net_is_host(void);
bool s2cp_net_is_multiplayer(void);
bool s2cp_net_broadcast_event(const s2cp_triggered_event_t *evt);
void s2cp_net_on_level_reset(uint32_t new_seed);
bool s2cp_net_broadcast_chest_event(const s2cp_chest_event_t *evt);
bool s2cp_net_broadcast_rival_event(const s2cp_rival_event_t *evt);
void s2cp_net_send_state_checksum(uint32_t tick,
                                  uint32_t level_seed,
                                  uint16_t player_count,
                                  uint32_t last_event_seq,
                                  uint64_t state_hash64);

/* Cross-module resync snapshot (frozen seam between gameplay_hooks.c and net_hooks.c) */
typedef struct s2cp_resync_snapshot {
    uint32_t server_tick;
    uint32_t level_seed;
    uint16_t floor_index;
    uint8_t  difficulty_slot_count; /* up to 6 */
    uint8_t  flags;                 /* bit0=floor_cleared, bit1=suspend_triggers */
    uint32_t director_elapsed_ms;
    uint32_t director_cooldown_ms;
    uint32_t last_event_seq;
    uint32_t kill_count_total;
    uint16_t last_event_id;
    uint16_t reserved;
    uint64_t active_mod_mask_lo;    /* Depot 777001_1001 subIDs 201..264 */
    uint64_t active_mod_mask_hi;    /* Depot 777001_1001 subIDs 265..328 (Quiet Sector = bit 4) */
    uint64_t director_rng_state;
} s2cp_resync_snapshot_t;

bool s2cp_gameplay_hooks_install(void);
void s2cp_gameplay_hooks_shutdown(void);
void s2cp_gameplay_on_remote_event(const s2cp_event_trigger_t *wire_evt);
void s2cp_gameplay_on_remote_chest_event(const s2cp_chest_event_t *evt);
void s2cp_gameplay_on_remote_rival_event(const s2cp_rival_event_t *evt);
void s2cp_gameplay_on_desync_reconcile(const s2cp_state_checksum_t *remote_cs);
uint64_t s2cp_gameplay_get_active_mod_mask(void);
bool s2cp_gameplay_export_resync_state(s2cp_resync_snapshot_t *out_snap);
bool s2cp_gameplay_export_active_rival_event(s2cp_rival_event_t *out_evt);
bool s2cp_gameplay_apply_resync_state(const s2cp_resync_snapshot_t *snap);
bool s2cp_gameplay_consume_desync_reconcile(uint32_t *out_last_event_seq);

/* In-game bilingual configuration UI & live-apply hooks */
bool s2cp_ui_use_russian(void);
bool s2cp_gameplay_is_in_active_run(void);
void s2cp_gameplay_get_startup_config(s2cp_config_t *out_cfg);
void s2cp_gameplay_apply_live_config(const s2cp_config_t *cfg);
void s2cp_net_apply_live_config(const s2cp_config_t *cfg);

/* Session-aware config sync & local isolation (implemented in net_hooks.c) */
s2cp_session_mode_t s2cp_net_get_session_mode(void);
void s2cp_net_get_local_config(s2cp_config_t *out_cfg);
void s2cp_net_set_local_config(const s2cp_config_t *cfg);
bool s2cp_net_get_remote_host_config(s2cp_config_t *out_cfg, uint16_t *out_seq);
void s2cp_net_broadcast_host_config(const s2cp_config_t *host_cfg);
void s2cp_net_clear_remote_host_config(void);

/* Load Depot 777001_1001 dynamic hash and S2CoopPlus_events.json registry (safe to re-invoke). */
bool s2cp_depot_load_runtime_assets(const char *explicit_depot_dir);

/* In-game self-test entrypoints (invoked on Unity main thread when S2CP_SELFTEST=1) */
bool s2cp_net_run_selftest(void);
bool s2cp_gameplay_run_selftest(void);

#ifdef __cplusplus
}
#endif

#endif /* S2CP_IL2CPP_API_H */
