#include "hook_x64.h"

#include <string.h>

#define S2CP_MAX_HOOKS 96u
#define S2CP_TRAMPOLINE_CAP 256u

static CRITICAL_SECTION g_hook_cs;
static bool             g_hook_cs_init = false;
static s2cp_hook_t     *g_installed_hooks[S2CP_MAX_HOOKS];
static size_t           g_installed_hook_count = 0u;

void s2cp_hooks_init(void) {
    if (!g_hook_cs_init) {
        InitializeCriticalSection(&g_hook_cs);
        g_hook_cs_init = true;
    }
}

void s2cp_hooks_shutdown(void) {
    s2cp_hook_remove_all();
    if (g_hook_cs_init) {
        DeleteCriticalSection(&g_hook_cs);
        g_hook_cs_init = false;
    }
}

bool s2cp_is_readable_ptr(const void *ptr, size_t len) {
    if (!ptr || len == 0u) {
        return false;
    }
    uintptr_t start = (uintptr_t)ptr;
    /* Reject obvious non-user-mode / low sentinel addresses on Win64. */
    if (start < 0x10000ULL || start > 0x7FFFFFFFFFFFULL) {
        return false;
    }
    uintptr_t cur = start;
    uintptr_t end = start + len;
    if (end < start) {
        return false;
    }

    while (cur < end) {
        MEMORY_BASIC_INFORMATION mbi;
        if (VirtualQuery((LPCVOID)cur, &mbi, sizeof(mbi)) == 0) {
            return false;
        }
        if (mbi.State != MEM_COMMIT) {
            return false;
        }
        DWORD prot = mbi.Protect & 0xFFu;
        if ((mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) != 0 ||
            prot == PAGE_NOACCESS) {
            return false;
        }
        if (prot != PAGE_READONLY &&
            prot != PAGE_READWRITE &&
            prot != PAGE_WRITECOPY &&
            prot != PAGE_EXECUTE_READ &&
            prot != PAGE_EXECUTE_READWRITE &&
            prot != PAGE_EXECUTE_WRITECOPY) {
            return false;
        }
        uintptr_t region_end = (uintptr_t)mbi.BaseAddress + (uintptr_t)mbi.RegionSize;
        if (region_end <= cur) {
            return false;
        }
        cur = region_end;
    }
    return true;
}

static bool is_legacy_prefix(uint8_t b) {
    switch (b) {
        case 0x26: case 0x2E: case 0x36: case 0x3E:
        case 0x64: case 0x65: case 0x66: case 0x67:
        case 0xF0: case 0xF2: case 0xF3:
            return true;
        default:
            return false;
    }
}

static bool decode_modrm(const uint8_t *code,
                         size_t max_len,
                         size_t *pos,
                         s2cp_x64_insn_t *out,
                         uint8_t *out_reg) {
    if (*pos >= max_len) {
        return false;
    }
    uint8_t modrm = code[(*pos)++];
    uint8_t mod = (uint8_t)((modrm >> 6) & 3u);
    uint8_t reg = (uint8_t)((modrm >> 3) & 7u);
    uint8_t rm  = (uint8_t)(modrm & 7u);
    if (out_reg) {
        *out_reg = reg;
    }

    if (mod != 3u && rm == 4u) {
        if (*pos >= max_len) {
            return false;
        }
        uint8_t sib = code[(*pos)++];
        uint8_t base = (uint8_t)(sib & 7u);
        if (mod == 0u && base == 5u) {
            if (*pos + 4u > max_len) {
                return false;
            }
            *pos += 4u;
            return true;
        }
    } else if (mod == 0u && rm == 5u) {
        if (*pos + 4u > max_len) {
            return false;
        }
        out->is_rip_modrm    = true;
        out->rip_disp_offset = (uint8_t)(*pos);
        *pos += 4u;
        return true;
    }

    if (mod == 1u) {
        if (*pos + 1u > max_len) {
            return false;
        }
        *pos += 1u;
    } else if (mod == 2u) {
        if (*pos + 4u > max_len) {
            return false;
        }
        *pos += 4u;
    }
    return true;
}

bool s2cp_x64_decode(const uint8_t *code, size_t max_len, s2cp_x64_insn_t *out) {
    if (!code || !out || max_len == 0u) {
        return false;
    }
    memset(out, 0, sizeof(*out));

    size_t pos = 0u;
    bool has_66 = false;
    bool has_67 = false;
    bool rex_w  = false;

    while (pos < max_len && is_legacy_prefix(code[pos])) {
        if (code[pos] == 0x66u) has_66 = true;
        if (code[pos] == 0x67u) has_67 = true;
        ++pos;
        if (pos > 6u) {
            return false;
        }
    }

    if (pos < max_len && (code[pos] & 0xF0u) == 0x40u) {
        rex_w = (code[pos] & 0x08u) != 0u;
        ++pos;
    }

    if (pos >= max_len) {
        return false;
    }

    uint8_t op = code[pos++];

    /* VEX 2-byte (C5), VEX 3-byte (C4), EVEX (62) */
    if (op == 0xC5u || op == 0xC4u || op == 0x62u) {
        uint8_t map_select = 1u;
        if (op == 0xC5u) {
            if (pos + 1u >= max_len) return false;
            ++pos;
        } else if (op == 0xC4u) {
            if (pos + 2u >= max_len) return false;
            map_select = (uint8_t)(code[pos] & 0x1Fu);
            pos += 2u;
        } else {
            if (pos + 3u >= max_len) return false;
            map_select = (uint8_t)(code[pos] & 0x07u);
            pos += 3u;
        }
        uint8_t vop = code[pos++];
        if (!decode_modrm(code, max_len, &pos, out, NULL)) {
            return false;
        }
        if (map_select == 3u ||
            (map_select == 1u && (vop == 0xC2u || vop == 0xC4u || vop == 0xC5u || vop == 0xC6u || (vop >= 0x71u && vop <= 0x73u)))) {
            if (pos + 1u > max_len) return false;
            ++pos;
        }
        out->len   = (uint8_t)pos;
        out->valid = (pos <= 15u);
        return out->valid;
    }

    /* Two-byte / Three-byte 0F opcodes */
    if (op == 0x0Fu) {
        if (pos >= max_len) return false;
        uint8_t op2 = code[pos++];

        if (op2 == 0x38u) {
            if (pos >= max_len) return false;
            ++pos; /* op3 */
            if (!decode_modrm(code, max_len, &pos, out, NULL)) return false;
            out->len   = (uint8_t)pos;
            out->valid = (pos <= 15u);
            return out->valid;
        }
        if (op2 == 0x3Au) {
            if (pos >= max_len) return false;
            ++pos; /* op3 */
            if (!decode_modrm(code, max_len, &pos, out, NULL)) return false;
            if (pos + 1u > max_len) return false;
            ++pos; /* imm8 */
            out->len   = (uint8_t)pos;
            out->valid = (pos <= 15u);
            return out->valid;
        }
        if (op2 >= 0x80u && op2 <= 0x8Fu) {
            if (pos + 4u > max_len) return false;
            out->is_rel_branch = true;
            out->is_jcc        = true;
            out->branch_opcode = op2;
            out->rel_offset    = (uint8_t)pos;
            out->rel_size      = 4u;
            pos += 4u;
            out->len   = (uint8_t)pos;
            out->valid = (pos <= 15u);
            return out->valid;
        }
        /* No-operand 0F opcodes */
        if (op2 == 0x05u || op2 == 0x06u || op2 == 0x07u || op2 == 0x08u ||
            op2 == 0x09u || op2 == 0x0Bu || op2 == 0x30u || op2 == 0x31u ||
            op2 == 0x32u || op2 == 0x33u || op2 == 0x34u || op2 == 0x35u ||
            op2 == 0x77u || op2 == 0xA0u || op2 == 0xA1u || op2 == 0xA2u ||
            op2 == 0xA8u || op2 == 0xA9u || op2 == 0xAAu ||
            (op2 >= 0xC8u && op2 <= 0xCFu)) {
            out->len   = (uint8_t)pos;
            out->valid = (pos <= 15u);
            return out->valid;
        }
        /* ModRM + imm8 0F opcodes */
        if (!decode_modrm(code, max_len, &pos, out, NULL)) return false;
        if (op2 == 0x70u || op2 == 0x71u || op2 == 0x72u || op2 == 0x73u ||
            op2 == 0xA4u || op2 == 0xACu || op2 == 0xBAu || op2 == 0xC2u ||
            op2 == 0xC4u || op2 == 0xC5u || op2 == 0xC6u) {
            if (pos + 1u > max_len) return false;
            ++pos;
        }
        out->len   = (uint8_t)pos;
        out->valid = (pos <= 15u);
        return out->valid;
    }

    /* 1-byte opcodes */
    uint8_t imm_size = 0u;
    uint8_t modrm_reg = 0u;
    uint8_t imm32_or_16 = (has_66 && !rex_w) ? 2u : 4u;

    if (op <= 0x3Fu) {
        uint8_t col = (uint8_t)(op & 7u);
        if (col < 4u) {
            if (!decode_modrm(code, max_len, &pos, out, NULL)) return false;
        } else if (col == 4u) {
            imm_size = 1u;
        } else if (col == 5u) {
            imm_size = imm32_or_16;
        } else {
            return false;
        }
    } else if (op >= 0x50u && op <= 0x5Fu) {
        /* push/pop reg */
    } else if (op == 0x63u) {
        if (!decode_modrm(code, max_len, &pos, out, NULL)) return false;
    } else if (op == 0x68u) {
        imm_size = imm32_or_16;
    } else if (op == 0x69u) {
        if (!decode_modrm(code, max_len, &pos, out, NULL)) return false;
        imm_size = imm32_or_16;
    } else if (op == 0x6Au) {
        imm_size = 1u;
    } else if (op == 0x6Bu) {
        if (!decode_modrm(code, max_len, &pos, out, NULL)) return false;
        imm_size = 1u;
    } else if (op >= 0x6Cu && op <= 0x6Fu) {
        /* ins/outs */
    } else if (op >= 0x70u && op <= 0x7Fu) {
        if (pos + 1u > max_len) return false;
        out->is_rel_branch = true;
        out->is_jcc        = true;
        out->branch_opcode = op;
        out->rel_offset    = (uint8_t)pos;
        out->rel_size      = 1u;
        ++pos;
    } else if (op == 0x80u || op == 0x82u || op == 0x83u) {
        if (!decode_modrm(code, max_len, &pos, out, NULL)) return false;
        imm_size = 1u;
    } else if (op == 0x81u) {
        if (!decode_modrm(code, max_len, &pos, out, NULL)) return false;
        imm_size = imm32_or_16;
    } else if ((op >= 0x84u && op <= 0x8Eu) || op == 0x8Fu) {
        if (!decode_modrm(code, max_len, &pos, out, NULL)) return false;
    } else if (op >= 0x90u && op <= 0x9Fu) {
        /* nop, xchg, etc. */
    } else if (op >= 0xA0u && op <= 0xA3u) {
        imm_size = has_67 ? 4u : 8u;
    } else if ((op >= 0xA4u && op <= 0xA7u) || (op >= 0xAAu && op <= 0xAFu)) {
        /* string ops */
    } else if (op == 0xA8u) {
        imm_size = 1u;
    } else if (op == 0xA9u) {
        imm_size = imm32_or_16;
    } else if (op >= 0xB0u && op <= 0xB7u) {
        imm_size = 1u;
    } else if (op >= 0xB8u && op <= 0xBFu) {
        imm_size = rex_w ? 8u : (has_66 ? 2u : 4u);
    } else if (op == 0xC0u || op == 0xC1u) {
        if (!decode_modrm(code, max_len, &pos, out, NULL)) return false;
        imm_size = 1u;
    } else if (op == 0xC2u || op == 0xCAu) {
        imm_size = 2u;
    } else if (op == 0xC3u || op == 0xC9u || op == 0xCBu || op == 0xCCu ||
               op == 0xF4u || op == 0xF5u || (op >= 0xF8u && op <= 0xFDu)) {
        /* 0 extra bytes */
    } else if (op == 0xC6u) {
        if (!decode_modrm(code, max_len, &pos, out, NULL)) return false;
        imm_size = 1u;
    } else if (op == 0xC7u) {
        if (!decode_modrm(code, max_len, &pos, out, NULL)) return false;
        imm_size = imm32_or_16;
    } else if (op == 0xC8u) {
        imm_size = 3u;
    } else if (op == 0xCDu) {
        imm_size = 1u;
    } else if ((op >= 0xD0u && op <= 0xD3u) || (op >= 0xD8u && op <= 0xDFu)) {
        if (!decode_modrm(code, max_len, &pos, out, NULL)) return false;
    } else if (op >= 0xE0u && op <= 0xE3u) {
        /* loop/jrcxz rel8: unsupported as trampoline prefix */
        return false;
    } else if (op >= 0xE4u && op <= 0xE7u) {
        imm_size = 1u;
    } else if (op == 0xE8u || op == 0xE9u) {
        if (pos + 4u > max_len) return false;
        out->is_rel_branch = true;
        out->is_jcc        = false;
        out->branch_opcode = op;
        out->rel_offset    = (uint8_t)pos;
        out->rel_size      = 4u;
        pos += 4u;
    } else if (op == 0xEBu) {
        if (pos + 1u > max_len) return false;
        out->is_rel_branch = true;
        out->is_jcc        = false;
        out->branch_opcode = op;
        out->rel_offset    = (uint8_t)pos;
        out->rel_size      = 1u;
        ++pos;
    } else if (op >= 0xECu && op <= 0xEFu) {
        /* in/out dx */
    } else if (op == 0xF6u) {
        if (!decode_modrm(code, max_len, &pos, out, &modrm_reg)) return false;
        if (modrm_reg <= 1u) imm_size = 1u;
    } else if (op == 0xF7u) {
        if (!decode_modrm(code, max_len, &pos, out, &modrm_reg)) return false;
        if (modrm_reg <= 1u) imm_size = imm32_or_16;
    } else if (op == 0xFEu || op == 0xFFu) {
        if (!decode_modrm(code, max_len, &pos, out, NULL)) return false;
    } else {
        return false;
    }

    if (pos + imm_size > max_len) {
        return false;
    }
    pos += imm_size;

    out->len   = (uint8_t)pos;
    out->valid = (pos > 0u && pos <= 15u);
    return out->valid;
}

static void write_i32_le(uint8_t *dst, int32_t v) {
    uint32_t u = (uint32_t)v;
    dst[0] = (uint8_t)(u & 0xFFu);
    dst[1] = (uint8_t)((u >> 8) & 0xFFu);
    dst[2] = (uint8_t)((u >> 16) & 0xFFu);
    dst[3] = (uint8_t)((u >> 24) & 0xFFu);
}

static void write_u64_le(uint8_t *dst, uint64_t v) {
    for (int i = 0; i < 8; ++i) {
        dst[i] = (uint8_t)((v >> (i * 8)) & 0xFFu);
    }
}

static int32_t read_i32_le(const uint8_t *src) {
    uint32_t u = (uint32_t)src[0] |
                 ((uint32_t)src[1] << 8) |
                 ((uint32_t)src[2] << 16) |
                 ((uint32_t)src[3] << 24);
    return (int32_t)u;
}

static void *alloc_near_trampoline(void *target, size_t size, bool *out_is_near) {
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    uintptr_t gran = (si.dwAllocationGranularity >= 0x10000u)
                         ? (uintptr_t)si.dwAllocationGranularity
                         : 0x10000u;

    uintptr_t tgt = (uintptr_t)target;
    const uintptr_t max_dist = 0x70000000ULL; /* 1.75 GB: safely inside +-2GB */
    uintptr_t min_addr = (tgt > max_dist) ? (tgt - max_dist) : 0x10000ULL;
    uintptr_t max_addr = tgt + max_dist;
    if (max_addr < tgt) {
        max_addr = 0x7FFFFFFF0000ULL;
    }

    uintptr_t min_user = (uintptr_t)si.lpMinimumApplicationAddress;
    uintptr_t max_user = (uintptr_t)si.lpMaximumApplicationAddress;
    if (min_addr < min_user) min_addr = min_user;
    if (max_addr > max_user) max_addr = max_user;

    /* Search downward then upward from target in region steps. */
    for (int dir = 0; dir < 2; ++dir) {
        uintptr_t cur = tgt & ~(gran - 1u);
        for (size_t steps = 0u; steps < 32768u; ++steps) {
            if (dir == 0) {
                if (cur < min_addr + gran) break;
                cur -= gran;
            } else {
                if (cur + gran > max_addr) break;
                cur += gran;
            }
            MEMORY_BASIC_INFORMATION mbi;
            if (VirtualQuery((LPCVOID)cur, &mbi, sizeof(mbi)) == 0) {
                break;
            }
            if (mbi.State == MEM_FREE && mbi.RegionSize >= size) {
                uintptr_t cand = ((uintptr_t)mbi.BaseAddress + (gran - 1u)) & ~(gran - 1u);
                if (cand >= min_addr && cand + size <= (uintptr_t)mbi.BaseAddress + mbi.RegionSize &&
                    cand + size <= max_addr) {
                    void *mem = VirtualAlloc((LPVOID)cand, size,
                                             MEM_COMMIT | MEM_RESERVE,
                                             PAGE_EXECUTE_READWRITE);
                    if (mem) {
                        int64_t diff = (int64_t)(uintptr_t)mem - (int64_t)tgt;
                        if (diff >= -0x7FFF0000LL && diff <= 0x7FFF0000LL) {
                            *out_is_near = true;
                            return mem;
                        }
                        VirtualFree(mem, 0, MEM_RELEASE);
                    }
                }
            }
            if (dir == 0) {
                cur = (uintptr_t)mbi.BaseAddress;
            } else {
                uintptr_t next = (uintptr_t)mbi.BaseAddress + mbi.RegionSize;
                if (next <= cur) break;
                cur = next & ~(gran - 1u);
            }
        }
    }

    *out_is_near = false;
    return VirtualAlloc(NULL, size, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
}

static size_t emit_abs_jmp(uint8_t *dst, uint64_t addr) {
    /* FF 25 00 00 00 00 <u64 addr> */
    dst[0] = 0xFFu;
    dst[1] = 0x25u;
    dst[2] = 0x00u;
    dst[3] = 0x00u;
    dst[4] = 0x00u;
    dst[5] = 0x00u;
    write_u64_le(dst + 6, addr);
    return 14u;
}

static bool write_patch(void *target, const uint8_t *bytes, size_t len) {
    DWORD old_prot = 0;
    if (!VirtualProtect(target, len, PAGE_EXECUTE_READWRITE, &old_prot)) {
        return false;
    }
    memcpy(target, bytes, len);
    DWORD unused = 0;
    (void)VirtualProtect(target, len, old_prot, &unused);
    FlushInstructionCache(GetCurrentProcess(), target, len);
    return true;
}

bool s2cp_hook_install(s2cp_hook_t *hook,
                       const char *name,
                       void *target,
                       void *detour,
                       void **out_original,
                       bool enable) {
    if (!hook || !target || !detour) {
        return false;
    }
    s2cp_hooks_init();

    memset(hook, 0, sizeof(*hook));
    hook->target       = target;
    hook->detour       = detour;
    hook->out_original = out_original;
    if (name) {
        size_t n = strlen(name);
        if (n >= sizeof(hook->name)) n = sizeof(hook->name) - 1u;
        memcpy(hook->name, name, n);
        hook->name[n] = '\0';
    }

    if (!s2cp_is_readable_ptr(target, 32u)) {
        return false;
    }

    /* Probe near-trampoline first so we know whether patch is 5 bytes (E9) or 14 bytes (FF 25). */
    bool is_near = false;
    uint8_t *tramp = (uint8_t *)alloc_near_trampoline(target, S2CP_TRAMPOLINE_CAP, &is_near);
    if (!tramp) {
        return false;
    }
    hook->trampoline            = tramp;
    hook->trampoline_alloc_size = S2CP_TRAMPOLINE_CAP;

    size_t min_patch = is_near ? 5u : 14u;
    const uint8_t *src = (const uint8_t *)target;

    size_t src_pos = 0u;
    size_t dst_pos = 0u;
    /* Reserve space at end of trampoline (offset 200+) for indirect 64-bit pointer slots if needed. */
    size_t slot_pos = 200u;

    while (src_pos < min_patch) {
        s2cp_x64_insn_t insn;
        if (!s2cp_x64_decode(src + src_pos, 15u, &insn) || !insn.valid) {
            VirtualFree(tramp, 0, MEM_RELEASE);
            memset(hook, 0, sizeof(*hook));
            return false;
        }
        if (src_pos + insn.len > S2CP_HOOK_MAX_PROLOGUE || dst_pos + 24u >= slot_pos) {
            VirtualFree(tramp, 0, MEM_RELEASE);
            memset(hook, 0, sizeof(*hook));
            return false;
        }

        const uint8_t *cur_src = src + src_pos;
        uint64_t next_orig = (uint64_t)(uintptr_t)(cur_src + insn.len);

        if (insn.is_rip_modrm) {
            memcpy(tramp + dst_pos, cur_src, insn.len);
            int32_t orig_disp = read_i32_le(cur_src + insn.rip_disp_offset);
            int64_t abs_target = (int64_t)next_orig + (int64_t)orig_disp;
            int64_t next_tramp = (int64_t)(uintptr_t)(tramp + dst_pos + insn.len);
            int64_t new_disp   = abs_target - next_tramp;
            if (new_disp < INT32_MIN || new_disp > INT32_MAX) {
                VirtualFree(tramp, 0, MEM_RELEASE);
                memset(hook, 0, sizeof(*hook));
                return false;
            }
            write_i32_le(tramp + dst_pos + insn.rip_disp_offset, (int32_t)new_disp);
            dst_pos += insn.len;
        } else if (insn.is_rel_branch) {
            int64_t rel_val = (insn.rel_size == 1u)
                                  ? (int64_t)(int8_t)cur_src[insn.rel_offset]
                                  : (int64_t)read_i32_le(cur_src + insn.rel_offset);
            uint64_t branch_target = (uint64_t)((int64_t)next_orig + rel_val);

            if (insn.branch_opcode == 0xE8u) {
                int64_t rel32 = (int64_t)branch_target - (int64_t)(uintptr_t)(tramp + dst_pos + 5u);
                if (rel32 >= INT32_MIN && rel32 <= INT32_MAX) {
                    tramp[dst_pos + 0] = 0xE8u;
                    write_i32_le(tramp + dst_pos + 1, (int32_t)rel32);
                    dst_pos += 5u;
                } else {
                    if (slot_pos + 8u > S2CP_TRAMPOLINE_CAP) {
                        VirtualFree(tramp, 0, MEM_RELEASE);
                        memset(hook, 0, sizeof(*hook));
                        return false;
                    }
                    write_u64_le(tramp + slot_pos, branch_target);
                    int64_t disp = (int64_t)(uintptr_t)(tramp + slot_pos) -
                                   (int64_t)(uintptr_t)(tramp + dst_pos + 6u);
                    tramp[dst_pos + 0] = 0xFFu;
                    tramp[dst_pos + 1] = 0x15u;
                    write_i32_le(tramp + dst_pos + 2, (int32_t)disp);
                    dst_pos += 6u;
                    slot_pos += 8u;
                }
            } else if (!insn.is_jcc) {
                int64_t rel32 = (int64_t)branch_target - (int64_t)(uintptr_t)(tramp + dst_pos + 5u);
                if (rel32 >= INT32_MIN && rel32 <= INT32_MAX) {
                    tramp[dst_pos + 0] = 0xE9u;
                    write_i32_le(tramp + dst_pos + 1, (int32_t)rel32);
                    dst_pos += 5u;
                } else {
                    dst_pos += emit_abs_jmp(tramp + dst_pos, branch_target);
                }
            } else {
                uint8_t cc = (insn.rel_size == 1u)
                                 ? (uint8_t)(insn.branch_opcode & 0x0Fu)
                                 : (uint8_t)(insn.branch_opcode & 0x0Fu);
                int64_t rel32 = (int64_t)branch_target - (int64_t)(uintptr_t)(tramp + dst_pos + 6u);
                if (rel32 >= INT32_MIN && rel32 <= INT32_MAX) {
                    tramp[dst_pos + 0] = 0x0Fu;
                    tramp[dst_pos + 1] = (uint8_t)(0x80u | cc);
                    write_i32_le(tramp + dst_pos + 2, (int32_t)rel32);
                    dst_pos += 6u;
                } else {
                    /* Inverted jcc +14; abs jmp */
                    tramp[dst_pos + 0] = (uint8_t)(0x70u | (cc ^ 1u));
                    tramp[dst_pos + 1] = 14u;
                    dst_pos += 2u;
                    dst_pos += emit_abs_jmp(tramp + dst_pos, branch_target);
                }
            }
        } else {
            memcpy(tramp + dst_pos, cur_src, insn.len);
            dst_pos += insn.len;
        }

        src_pos += insn.len;
    }

    /* Append jump back to target + src_pos */
    uint64_t resume_addr = (uint64_t)(uintptr_t)(src + src_pos);
    int64_t resume_rel = (int64_t)resume_addr - (int64_t)(uintptr_t)(tramp + dst_pos + 5u);
    if (resume_rel >= INT32_MIN && resume_rel <= INT32_MAX) {
        tramp[dst_pos + 0] = 0xE9u;
        write_i32_le(tramp + dst_pos + 1, (int32_t)resume_rel);
        dst_pos += 5u;
    } else {
        dst_pos += emit_abs_jmp(tramp + dst_pos, resume_addr);
    }

    /* If near patch (5 bytes), put an abs jmp relay in trampoline for detour (since our DLL may be >2GB away from GameAssembly). */
    size_t relay_offset = dst_pos;
    if (is_near) {
        dst_pos += emit_abs_jmp(tramp + dst_pos, (uint64_t)(uintptr_t)detour);
    }

    FlushInstructionCache(GetCurrentProcess(), tramp, dst_pos);

    memcpy(hook->orig_bytes, src, src_pos);
    hook->patch_size = src_pos;
    hook->installed  = true;
    hook->enabled    = false;

    if (out_original) {
        *out_original = tramp;
    }

    EnterCriticalSection(&g_hook_cs);
    if (g_installed_hook_count < S2CP_MAX_HOOKS) {
        g_installed_hooks[g_installed_hook_count++] = hook;
    }
    LeaveCriticalSection(&g_hook_cs);

    if (enable) {
        /* Build patch bytes using relay_offset if near. */
        uint8_t patch[S2CP_HOOK_MAX_PROLOGUE];
        memset(patch, 0x90, src_pos);
        if (is_near) {
            int64_t rel = (int64_t)(uintptr_t)(tramp + relay_offset) -
                          (int64_t)(uintptr_t)((uint8_t *)target + 5u);
            if (rel < INT32_MIN || rel > INT32_MAX) {
                s2cp_hook_remove(hook);
                return false;
            }
            patch[0] = 0xE9u;
            write_i32_le(patch + 1, (int32_t)rel);
        } else {
            emit_abs_jmp(patch, (uint64_t)(uintptr_t)detour);
        }

        EnterCriticalSection(&g_hook_cs);
        bool ok = write_patch(target, patch, src_pos);
        if (ok) {
            hook->enabled = true;
        }
        LeaveCriticalSection(&g_hook_cs);
        if (!ok) {
            s2cp_hook_remove(hook);
            return false;
        }
    }

    return true;
}

bool s2cp_hook_set_enabled(s2cp_hook_t *hook, bool enable) {
    if (!hook || !hook->installed) {
        return false;
    }
    EnterCriticalSection(&g_hook_cs);
    if (hook->enabled == enable) {
        LeaveCriticalSection(&g_hook_cs);
        return true;
    }

    bool ok = false;
    if (!enable) {
        ok = write_patch(hook->target, hook->orig_bytes, hook->patch_size);
        if (ok) {
            hook->enabled = false;
        }
    } else {
        /* Note: re-enable uses 14-byte or near-relay if patch_size == 5. */
        uint8_t patch[S2CP_HOOK_MAX_PROLOGUE];
        memset(patch, 0x90, hook->patch_size);
        if (hook->patch_size < 14u) {
            /* Near trampoline always places abs relay right after resume jump? We can scan or simpler: store relay! */
            int64_t diff = (int64_t)(uintptr_t)hook->trampoline - (int64_t)(uintptr_t)hook->target;
            if (diff < -0x7FFF0000LL || diff > 0x7FFF0000LL) {
                LeaveCriticalSection(&g_hook_cs);
                return false;
            }
            /* Find the FF 25 00 00 00 00 detour relay at end of trampoline */
            uint8_t *t = (uint8_t *)hook->trampoline;
            size_t found_relay = 0u;
            for (size_t i = 0u; i + 14u <= 198u; ++i) {
                if (t[i] == 0xFFu && t[i + 1] == 0x25u &&
                    t[i + 2] == 0u && t[i + 3] == 0u && t[i + 4] == 0u && t[i + 5] == 0u) {
                    uint64_t addr = 0;
                    for (int b = 0; b < 8; ++b) {
                        addr |= ((uint64_t)t[i + 6 + b]) << (b * 8);
                    }
                    if (addr == (uint64_t)(uintptr_t)hook->detour) {
                        found_relay = i;
                        break;
                    }
                }
            }
            if (found_relay == 0u) {
                LeaveCriticalSection(&g_hook_cs);
                return false;
            }
            int64_t rel = (int64_t)(uintptr_t)(t + found_relay) -
                          (int64_t)(uintptr_t)((uint8_t *)hook->target + 5u);
            patch[0] = 0xE9u;
            write_i32_le(patch + 1, (int32_t)rel);
        } else {
            emit_abs_jmp(patch, (uint64_t)(uintptr_t)hook->detour);
        }
        ok = write_patch(hook->target, patch, hook->patch_size);
        if (ok) {
            hook->enabled = true;
        }
    }
    LeaveCriticalSection(&g_hook_cs);
    return ok;
}

void s2cp_hook_remove(s2cp_hook_t *hook) {
    if (!hook || !hook->installed) {
        return;
    }
    (void)s2cp_hook_set_enabled(hook, false);

    EnterCriticalSection(&g_hook_cs);
    for (size_t i = 0u; i < g_installed_hook_count; ++i) {
        if (g_installed_hooks[i] == hook) {
            g_installed_hooks[i] = g_installed_hooks[--g_installed_hook_count];
            break;
        }
    }
    if (hook->trampoline) {
        VirtualFree(hook->trampoline, 0, MEM_RELEASE);
        hook->trampoline = NULL;
    }
    hook->installed = false;
    LeaveCriticalSection(&g_hook_cs);
}

void s2cp_hook_remove_all(void) {
    if (!g_hook_cs_init) {
        return;
    }
    EnterCriticalSection(&g_hook_cs);
    while (g_installed_hook_count > 0u) {
        s2cp_hook_t *h = g_installed_hooks[g_installed_hook_count - 1u];
        LeaveCriticalSection(&g_hook_cs);
        s2cp_hook_remove(h);
        EnterCriticalSection(&g_hook_cs);
    }
    LeaveCriticalSection(&g_hook_cs);
}
