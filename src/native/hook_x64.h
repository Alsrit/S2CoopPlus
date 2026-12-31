#ifndef S2CP_HOOK_X64_H
#define S2CP_HOOK_X64_H

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define S2CP_HOOK_MAX_PROLOGUE 32u

typedef struct s2cp_x64_insn {
    uint8_t len;
    bool    valid;
    bool    is_rip_modrm;
    uint8_t rip_disp_offset;
    bool    is_rel_branch;
    uint8_t rel_offset;
    uint8_t rel_size; /* 1 or 4 */
    uint8_t branch_opcode; /* 0xE8=call, 0xE9/0xEB=jmp, 0x70..0x7F or 0x80..0x8F=jcc */
    bool    is_jcc;
} s2cp_x64_insn_t;

typedef struct s2cp_hook {
    void    *target;
    void    *detour;
    void    *trampoline;
    void   **out_original;
    uint8_t  orig_bytes[S2CP_HOOK_MAX_PROLOGUE];
    size_t   patch_size;
    size_t   trampoline_alloc_size;
    bool     installed;
    bool     enabled;
    char     name[96];
} s2cp_hook_t;

/* Initialize/shutdown hook subsystem (critical section, list tracking). */
void s2cp_hooks_init(void);
void s2cp_hooks_shutdown(void);

/* Decode one x86-64 instruction at code[0..max_len-1]. */
bool s2cp_x64_decode(const uint8_t *code, size_t max_len, s2cp_x64_insn_t *out);

/* Safe memory readability validation via VirtualQuery (never uses MSVC __try). */
bool s2cp_is_readable_ptr(const void *ptr, size_t len);

/* Install an inline x64 trampoline hook (enabled immediately if enable=true). */
bool s2cp_hook_install(s2cp_hook_t *hook,
                       const char *name,
                       void *target,
                       void *detour,
                       void **out_original,
                       bool enable);

bool s2cp_hook_set_enabled(s2cp_hook_t *hook, bool enable);
void s2cp_hook_remove(s2cp_hook_t *hook);
void s2cp_hook_remove_all(void);

#ifdef __cplusplus
}
#endif

#endif /* S2CP_HOOK_X64_H */
