/*
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 PengVIn contributors
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 *
 * PengVIn Native Linux Mod ABI v1 (C11 / C++11 compatible)
 *
 * Export `pengvin_mod_entry` with signature `pengvin_mod_entry_fn`:
 *
 *     bool pengvin_mod_entry(const pengvin_host_api_t *host,
 *                            pengvin_mod_callbacks_t *callbacks);
 *
 * Check `host->abi_version == PENGVIN_MOD_ABI_VERSION` and
 * `host->size >= sizeof(pengvin_host_api_t)`, or to also run on an older host,
 * `host->size >= offsetof(pengvin_host_api_t, <the first field not needed>)`. Never unwind or throw C++
 * exceptions across any callback boundary.
 */

#ifndef PENGVIN_MOD_H
#define PENGVIN_MOD_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PENGVIN_MOD_ABI_VERSION 1u
/* Newest minor ABI version this header describes (1.8); a mod names the one it needs as
 * `abi = "1.8"` in mod.toml, and a host refuses one newer than its own. */
#define PENGVIN_MOD_ABI_MINOR 8u
#define PENGVIN_MOD_ENTRY_SYMBOL "pengvin_mod_entry"

/* Borrowed UTF-8 byte view (no trailing NUL required). */
typedef struct pengvin_utf8 {
    const uint8_t *data;
    size_t len;
} pengvin_utf8_t;

#ifdef __cplusplus
#define PENGVIN_UTF8_LIT(literal) \
    pengvin_utf8_t{ reinterpret_cast<const uint8_t *>(literal), sizeof(literal) - 1u }
#else
#define PENGVIN_UTF8_LIT(literal) \
    ((pengvin_utf8_t){ (const uint8_t *)(literal), sizeof(literal) - 1u })
#endif

/* Logging severity levels. */
typedef uint8_t pengvin_log_level_t;
#define PENGVIN_LOG_ERROR ((pengvin_log_level_t)0u)
#define PENGVIN_LOG_WARN  ((pengvin_log_level_t)1u)
#define PENGVIN_LOG_INFO  ((pengvin_log_level_t)2u)
#define PENGVIN_LOG_DEBUG ((pengvin_log_level_t)3u)

/* Input block bitmasks (1-frame auto-lapsing). */
#define PENGVIN_BLOCK_KEYBOARD (1u << 0)
#define PENGVIN_BLOCK_PAD_NAV  (1u << 1)
#define PENGVIN_BLOCK_ALL_PAD  (1u << 2)
#define PENGVIN_BLOCK_MOUSE    (1u << 3)

/* Modifier flags for key chords and on_key callbacks. */
#define PENGVIN_MOD_CTRL  ((uint8_t)(1u << 0))
#define PENGVIN_MOD_SHIFT ((uint8_t)(1u << 1))
#define PENGVIN_MOD_ALT   ((uint8_t)(1u << 2))

/* GameInput-compatible gamepad button bitmasks. */
#define PENGVIN_PAD_MENU           (1u << 0)
#define PENGVIN_PAD_VIEW           (1u << 1)
#define PENGVIN_PAD_A              (1u << 2)
#define PENGVIN_PAD_B              (1u << 3)
#define PENGVIN_PAD_X              (1u << 4)
#define PENGVIN_PAD_Y              (1u << 5)
#define PENGVIN_PAD_DPAD_UP        (1u << 6)
#define PENGVIN_PAD_DPAD_DOWN      (1u << 7)
#define PENGVIN_PAD_DPAD_LEFT      (1u << 8)
#define PENGVIN_PAD_DPAD_RIGHT     (1u << 9)
#define PENGVIN_PAD_LEFT_SHOULDER  (1u << 10)
#define PENGVIN_PAD_RIGHT_SHOULDER (1u << 11)
#define PENGVIN_PAD_LEFT_THUMB     (1u << 12)
#define PENGVIN_PAD_RIGHT_THUMB    (1u << 13)
#define PENGVIN_PAD_NAV_MASK \
    (PENGVIN_PAD_A | PENGVIN_PAD_B | PENGVIN_PAD_DPAD_UP | PENGVIN_PAD_DPAD_DOWN | \
     PENGVIN_PAD_DPAD_LEFT | PENGVIN_PAD_DPAD_RIGHT)
#define PENGVIN_PAD_ALL_BUTTONS 0x3FFFu

/* Controller vendor glyph families. */
typedef uint8_t pengvin_pad_vendor_t;
#define PENGVIN_PAD_VENDOR_GENERIC     ((pengvin_pad_vendor_t)0u)
#define PENGVIN_PAD_VENDOR_XBOX        ((pengvin_pad_vendor_t)1u)
#define PENGVIN_PAD_VENDOR_PLAYSTATION ((pengvin_pad_vendor_t)2u)
#define PENGVIN_PAD_VENDOR_SWITCH      ((pengvin_pad_vendor_t)3u)

/* Standard Windows virtual-key codes (winuser.h). */
#define PENGVIN_VK_BACK       ((uint8_t)0x08u)
#define PENGVIN_VK_TAB        ((uint8_t)0x09u)
#define PENGVIN_VK_RETURN     ((uint8_t)0x0Du)
#define PENGVIN_VK_SHIFT      ((uint8_t)0x10u)
#define PENGVIN_VK_CONTROL    ((uint8_t)0x11u)
#define PENGVIN_VK_MENU       ((uint8_t)0x12u)
#define PENGVIN_VK_PAUSE      ((uint8_t)0x13u)
#define PENGVIN_VK_CAPITAL    ((uint8_t)0x14u)
#define PENGVIN_VK_ESCAPE     ((uint8_t)0x1Bu)
#define PENGVIN_VK_SPACE      ((uint8_t)0x20u)
#define PENGVIN_VK_PRIOR      ((uint8_t)0x21u)
#define PENGVIN_VK_NEXT       ((uint8_t)0x22u)
#define PENGVIN_VK_END        ((uint8_t)0x23u)
#define PENGVIN_VK_HOME       ((uint8_t)0x24u)
#define PENGVIN_VK_LEFT       ((uint8_t)0x25u)
#define PENGVIN_VK_UP         ((uint8_t)0x26u)
#define PENGVIN_VK_RIGHT      ((uint8_t)0x27u)
#define PENGVIN_VK_DOWN       ((uint8_t)0x28u)
#define PENGVIN_VK_INSERT     ((uint8_t)0x2Du)
#define PENGVIN_VK_DELETE     ((uint8_t)0x2Eu)

#define PENGVIN_VK_0          ((uint8_t)0x30u)
#define PENGVIN_VK_1          ((uint8_t)0x31u)
#define PENGVIN_VK_2          ((uint8_t)0x32u)
#define PENGVIN_VK_3          ((uint8_t)0x33u)
#define PENGVIN_VK_4          ((uint8_t)0x34u)
#define PENGVIN_VK_5          ((uint8_t)0x35u)
#define PENGVIN_VK_6          ((uint8_t)0x36u)
#define PENGVIN_VK_7          ((uint8_t)0x37u)
#define PENGVIN_VK_8          ((uint8_t)0x38u)
#define PENGVIN_VK_9          ((uint8_t)0x39u)

#define PENGVIN_VK_A          ((uint8_t)0x41u)
#define PENGVIN_VK_B          ((uint8_t)0x42u)
#define PENGVIN_VK_C          ((uint8_t)0x43u)
#define PENGVIN_VK_D          ((uint8_t)0x44u)
#define PENGVIN_VK_E          ((uint8_t)0x45u)
#define PENGVIN_VK_F          ((uint8_t)0x46u)
#define PENGVIN_VK_G          ((uint8_t)0x47u)
#define PENGVIN_VK_H          ((uint8_t)0x48u)
#define PENGVIN_VK_I          ((uint8_t)0x49u)
#define PENGVIN_VK_J          ((uint8_t)0x4Au)
#define PENGVIN_VK_K          ((uint8_t)0x4Bu)
#define PENGVIN_VK_L          ((uint8_t)0x4Cu)
#define PENGVIN_VK_M          ((uint8_t)0x4Du)
#define PENGVIN_VK_N          ((uint8_t)0x4Eu)
#define PENGVIN_VK_O          ((uint8_t)0x4Fu)
#define PENGVIN_VK_P          ((uint8_t)0x50u)
#define PENGVIN_VK_Q          ((uint8_t)0x51u)
#define PENGVIN_VK_R          ((uint8_t)0x52u)
#define PENGVIN_VK_S          ((uint8_t)0x53u)
#define PENGVIN_VK_T          ((uint8_t)0x54u)
#define PENGVIN_VK_U          ((uint8_t)0x55u)
#define PENGVIN_VK_V          ((uint8_t)0x56u)
#define PENGVIN_VK_W          ((uint8_t)0x57u)
#define PENGVIN_VK_X          ((uint8_t)0x58u)
#define PENGVIN_VK_Y          ((uint8_t)0x59u)
#define PENGVIN_VK_Z          ((uint8_t)0x5Au)

#define PENGVIN_VK_NUMPAD0    ((uint8_t)0x60u)
#define PENGVIN_VK_NUMPAD1    ((uint8_t)0x61u)
#define PENGVIN_VK_NUMPAD2    ((uint8_t)0x62u)
#define PENGVIN_VK_NUMPAD3    ((uint8_t)0x63u)
#define PENGVIN_VK_NUMPAD4    ((uint8_t)0x64u)
#define PENGVIN_VK_NUMPAD5    ((uint8_t)0x65u)
#define PENGVIN_VK_NUMPAD6    ((uint8_t)0x66u)
#define PENGVIN_VK_NUMPAD7    ((uint8_t)0x67u)
#define PENGVIN_VK_NUMPAD8    ((uint8_t)0x68u)
#define PENGVIN_VK_NUMPAD9    ((uint8_t)0x69u)
#define PENGVIN_VK_MULTIPLY   ((uint8_t)0x6Au)
#define PENGVIN_VK_ADD        ((uint8_t)0x6Bu)
#define PENGVIN_VK_SUBTRACT   ((uint8_t)0x6Du)
#define PENGVIN_VK_DECIMAL    ((uint8_t)0x6Eu)
#define PENGVIN_VK_DIVIDE     ((uint8_t)0x6Fu)

#define PENGVIN_VK_F1         ((uint8_t)0x70u)
#define PENGVIN_VK_F2         ((uint8_t)0x71u)
#define PENGVIN_VK_F3         ((uint8_t)0x72u)
#define PENGVIN_VK_F4         ((uint8_t)0x73u)
#define PENGVIN_VK_F5         ((uint8_t)0x74u)
#define PENGVIN_VK_F6         ((uint8_t)0x75u)
#define PENGVIN_VK_F7         ((uint8_t)0x76u)
#define PENGVIN_VK_F8         ((uint8_t)0x77u)
#define PENGVIN_VK_F9         ((uint8_t)0x78u)
#define PENGVIN_VK_F10        ((uint8_t)0x79u)
#define PENGVIN_VK_F11        ((uint8_t)0x7Au)
#define PENGVIN_VK_F12        ((uint8_t)0x7Bu)

#define PENGVIN_VK_LSHIFT     ((uint8_t)0xA0u)
#define PENGVIN_VK_RSHIFT     ((uint8_t)0xA1u)
#define PENGVIN_VK_LCONTROL   ((uint8_t)0xA2u)
#define PENGVIN_VK_RCONTROL   ((uint8_t)0xA3u)
#define PENGVIN_VK_LMENU      ((uint8_t)0xA4u)
#define PENGVIN_VK_RMENU      ((uint8_t)0xA5u)

#define PENGVIN_VK_OEM_1      ((uint8_t)0xBAu)
#define PENGVIN_VK_OEM_PLUS   ((uint8_t)0xBBu)
#define PENGVIN_VK_OEM_COMMA  ((uint8_t)0xBCu)
#define PENGVIN_VK_OEM_MINUS  ((uint8_t)0xBDu)
#define PENGVIN_VK_OEM_PERIOD ((uint8_t)0xBEu)
#define PENGVIN_VK_OEM_2      ((uint8_t)0xBFu)
#define PENGVIN_VK_OEM_3      ((uint8_t)0xC0u)
#define PENGVIN_VK_OEM_4      ((uint8_t)0xDBu)
#define PENGVIN_VK_OEM_5      ((uint8_t)0xDCu)
#define PENGVIN_VK_OEM_6      ((uint8_t)0xDDu)
#define PENGVIN_VK_OEM_7      ((uint8_t)0xDEu)

#define PENGVIN_VK_GAMEPAD_A                        ((uint8_t)0xC3u)
#define PENGVIN_VK_GAMEPAD_B                        ((uint8_t)0xC4u)
#define PENGVIN_VK_GAMEPAD_X                        ((uint8_t)0xC5u)
#define PENGVIN_VK_GAMEPAD_Y                        ((uint8_t)0xC6u)
#define PENGVIN_VK_GAMEPAD_RIGHT_SHOULDER           ((uint8_t)0xC7u)
#define PENGVIN_VK_GAMEPAD_LEFT_SHOULDER            ((uint8_t)0xC8u)
#define PENGVIN_VK_GAMEPAD_LEFT_TRIGGER             ((uint8_t)0xC9u)
#define PENGVIN_VK_GAMEPAD_RIGHT_TRIGGER            ((uint8_t)0xCAu)
#define PENGVIN_VK_GAMEPAD_DPAD_UP                  ((uint8_t)0xCBu)
#define PENGVIN_VK_GAMEPAD_DPAD_DOWN                ((uint8_t)0xCCu)
#define PENGVIN_VK_GAMEPAD_DPAD_LEFT                ((uint8_t)0xCDu)
#define PENGVIN_VK_GAMEPAD_DPAD_RIGHT               ((uint8_t)0xCEu)
#define PENGVIN_VK_GAMEPAD_MENU                     ((uint8_t)0xCFu)
#define PENGVIN_VK_GAMEPAD_VIEW                     ((uint8_t)0xD0u)
#define PENGVIN_VK_GAMEPAD_LEFT_THUMBSTICK_BUTTON   ((uint8_t)0xD1u)
#define PENGVIN_VK_GAMEPAD_RIGHT_THUMBSTICK_BUTTON  ((uint8_t)0xD2u)

/* Event flags. */
#define PENGVIN_EVENT_DEFERRED     (1u << 0)
#define PENGVIN_EVENT_EXCLUDE_SELF (1u << 1)

/* File watcher constants. */
#define PENGVIN_PLAN_AS_USUAL      0u
#define PENGVIN_PLAN_PREFIX        1u
#define PENGVIN_PLAN_SKIP          2u
#define PENGVIN_PATH_DSTORAGE      0u
#define PENGVIN_PATH_READFILE      1u
#define PENGVIN_COMPRESSION_NONE   0u
#define PENGVIN_COMPRESSION_ZLIB   1u
#define PENGVIN_COMPRESSION_BCPACK 2u

/* --- Actions --- */

typedef uint32_t pengvin_action_id_t;
typedef void (*pengvin_action_fn)(uintptr_t user, pengvin_action_id_t id);

typedef struct pengvin_key_chord {
    uint8_t vk;
    uint8_t modifiers;
} pengvin_key_chord_t;

typedef struct pengvin_pad_chord {
    uint32_t buttons;
} pengvin_pad_chord_t;

typedef struct pengvin_action_desc {
    uint32_t size;
    pengvin_utf8_t id;
    pengvin_utf8_t label;
    pengvin_utf8_t description;
    pengvin_key_chord_t default_key;
    bool consume;
    pengvin_pad_chord_t default_pad;
    pengvin_action_fn callback;
    uintptr_t user;
} pengvin_action_desc_t;

typedef struct pengvin_actions_api {
    uintptr_t ctx;
    pengvin_action_id_t (*register_action)(uintptr_t ctx, const pengvin_action_desc_t *desc);
} pengvin_actions_api_t;

typedef struct pengvin_actions_ext_api {
    uintptr_t ctx;
    bool (*is_down)(uintptr_t ctx, pengvin_action_id_t id);
    bool (*get_binding)(
        uintptr_t ctx,
        pengvin_action_id_t id,
        pengvin_key_chord_t *out_key,
        pengvin_pad_chord_t *out_pad);
    size_t (*format_binding)(uintptr_t ctx, pengvin_action_id_t id, uint8_t *buf, size_t cap);
} pengvin_actions_ext_api_t;

/* --- Config --- */

typedef uint32_t pengvin_config_id_t;
typedef void (*pengvin_config_bool_fn)(uintptr_t user, pengvin_config_id_t id, bool value);
typedef void (*pengvin_config_int_fn)(uintptr_t user, pengvin_config_id_t id, int64_t value);
typedef void (*pengvin_config_float_fn)(uintptr_t user, pengvin_config_id_t id, double value);
typedef void (*pengvin_config_choice_fn)(uintptr_t user, pengvin_config_id_t id, uint32_t index);
typedef void (*pengvin_config_button_fn)(uintptr_t user, pengvin_config_id_t id);

typedef struct pengvin_config_api {
    uintptr_t ctx;
    pengvin_config_id_t (*register_bool)(
        uintptr_t ctx,
        pengvin_utf8_t key,
        pengvin_utf8_t label,
        pengvin_utf8_t description,
        bool default_val,
        pengvin_config_bool_fn on_change,
        uintptr_t user);
    pengvin_config_id_t (*register_int)(
        uintptr_t ctx,
        pengvin_utf8_t key,
        pengvin_utf8_t label,
        pengvin_utf8_t description,
        int64_t default_val,
        int64_t min_val,
        int64_t max_val,
        int64_t step,
        pengvin_config_int_fn on_change,
        uintptr_t user);
    pengvin_config_id_t (*register_float)(
        uintptr_t ctx,
        pengvin_utf8_t key,
        pengvin_utf8_t label,
        pengvin_utf8_t description,
        double default_val,
        double min_val,
        double max_val,
        double step,
        pengvin_config_float_fn on_change,
        uintptr_t user);
    pengvin_config_id_t (*register_choice)(
        uintptr_t ctx,
        pengvin_utf8_t key,
        pengvin_utf8_t label,
        pengvin_utf8_t description,
        const pengvin_utf8_t *options,
        size_t option_count,
        uint32_t default_index,
        pengvin_config_choice_fn on_change,
        uintptr_t user);
    pengvin_config_id_t (*register_button)(
        uintptr_t ctx,
        pengvin_utf8_t key,
        pengvin_utf8_t label,
        pengvin_utf8_t description,
        pengvin_config_button_fn on_press,
        uintptr_t user);
    bool (*get_bool)(uintptr_t ctx, pengvin_config_id_t id);
    bool (*set_bool)(uintptr_t ctx, pengvin_config_id_t id, bool value);
    int64_t (*get_int)(uintptr_t ctx, pengvin_config_id_t id);
    bool (*set_int)(uintptr_t ctx, pengvin_config_id_t id, int64_t value);
    double (*get_float)(uintptr_t ctx, pengvin_config_id_t id);
    bool (*set_float)(uintptr_t ctx, pengvin_config_id_t id, double value);
    uint32_t (*get_choice)(uintptr_t ctx, pengvin_config_id_t id);
    bool (*set_choice)(uintptr_t ctx, pengvin_config_id_t id, uint32_t index);
} pengvin_config_api_t;

/* --- Natives, Memory, Hooks --- */

typedef struct pengvin_natives_api {
    uint64_t (*resolve)(pengvin_utf8_t name);
    bool (*exists)(uint64_t hash);
    bool (*invoke)(
        uint64_t hash,
        const uint64_t *args,
        size_t arg_count,
        uint64_t *results,
        size_t result_cap);
    bool (*on_script_thread)(void);
    uintptr_t (*script_thread)(void);
} pengvin_natives_api_t;

typedef struct pengvin_memory_api {
    bool (*read)(uintptr_t addr, uint8_t *out, size_t len);
    bool (*write)(uintptr_t addr, const uint8_t *data, size_t len);
    bool (*is_readable)(uintptr_t addr, size_t len);
    uintptr_t (*find_pattern)(uintptr_t start, size_t len, pengvin_utf8_t pattern);
    bool (*call_win64)(
        uintptr_t func,
        const uint64_t *args,
        size_t arg_count,
        uint64_t *out_rax,
        uint32_t *out_signal);
    uintptr_t (*title_tls_block)(void);
    uint32_t (*win32_tid)(void);
} pengvin_memory_api_t;

typedef bool (*pengvin_script_observer_fn)(uintptr_t user, uintptr_t thread, uint32_t frame);
typedef void (*pengvin_guarded_fn)(uintptr_t arg);

typedef struct pengvin_memory_ext_api {
    uintptr_t ctx;
    bool (*run_guarded)(
        uintptr_t ctx,
        pengvin_guarded_fn func,
        uintptr_t arg,
        uint32_t *out_signal,
        uintptr_t *out_addr);
    uintptr_t (*current_script_thread)(uintptr_t ctx);
    uint64_t (*register_script_observer)(
        uintptr_t ctx,
        pengvin_script_observer_fn cb,
        uintptr_t user);
    bool (*unregister_script_observer)(uintptr_t ctx, uint64_t handle);
    bool (*patch_live)(
        uintptr_t ctx,
        uintptr_t addr,
        const uint8_t *expected,
        const uint8_t *new_bytes,
        size_t len);
    void (*output_size)(uintptr_t ctx, uint32_t *out_w, uint32_t *out_h);
} pengvin_memory_ext_api_t;

/* Saved Win64 register frame (0x190 bytes, 8-byte aligned). */
typedef struct pengvin_regs {
    uint64_t xmm[16][2];
    uint64_t rsp;
    uint64_t r15;
    uint64_t r14;
    uint64_t r13;
    uint64_t r12;
    uint64_t rbp;
    uint64_t rdi;
    uint64_t rsi;
    uint64_t rbx;
    uint64_t r11;
    uint64_t r10;
    uint64_t r9;
    uint64_t r8;
    uint64_t rdx;
    uint64_t rcx;
    uint64_t rax;
    uint64_t flags;
    uint64_t ret;
} pengvin_regs_t;

/* Linux System V ABI hook callback. */
typedef void (*pengvin_hook_callback_fn)(uintptr_t user, pengvin_regs_t *regs);

typedef struct pengvin_hooks_api {
    uintptr_t ctx;
    bool (*stage_patch)(
        uintptr_t ctx,
        uintptr_t addr,
        const uint8_t *expected,
        const uint8_t *new_bytes,
        size_t len);
    bool (*stage_entry)(
        uintptr_t ctx,
        uintptr_t addr,
        const uint8_t *expected,
        size_t expected_len,
        pengvin_hook_callback_fn before,
        pengvin_hook_callback_fn after,
        uintptr_t user,
        const uint64_t *gate);
    bool (*stage_call)(
        uintptr_t ctx,
        uintptr_t site,
        uintptr_t target,
        pengvin_hook_callback_fn before,
        pengvin_hook_callback_fn after,
        uintptr_t user,
        const uint64_t *gate,
        bool skippable);
    bool (*install_detour)(
        uintptr_t ctx,
        uintptr_t target,
        const uint8_t *expected,
        size_t expected_len,
        uintptr_t detour,
        uintptr_t *out_trampoline);
    bool (*remove_detour)(uintptr_t ctx, uintptr_t target);
    uintptr_t (*trampoline_for)(uintptr_t addr);
    uintptr_t (*alloc_near_stub)(const uint8_t *code, size_t len);
} pengvin_hooks_api_t;

/* --- Input --- */

typedef struct pengvin_pad {
    uint32_t buttons;
    float left_trigger;
    float right_trigger;
    float left_x;
    float left_y;
    float right_x;
    float right_y;
} pengvin_pad_t;

typedef struct pengvin_input_api {
    uintptr_t ctx;
    bool (*focus)(uintptr_t ctx, bool active);
    void (*block_title)(uintptr_t ctx, uint32_t mask);
    bool (*is_key_down)(uint8_t vk);
    bool (*pad_state)(uint32_t slot, pengvin_pad_t *out);
    pengvin_pad_vendor_t (*pad_vendor)(uint32_t slot);
    bool (*pointer_pos)(float *out_x, float *out_y);
    void (*set_cursor_visible)(uintptr_t ctx, bool visible);
    bool (*window_focused)(void);
} pengvin_input_api_t;

/* --- Overlay --- */

typedef void (*pengvin_shape_fn)(
    uintptr_t ctx, float, float, float, float, float, float, float, float, float);
typedef void (*pengvin_outline_fn)(
    uintptr_t ctx, float, float, float, float, float, float, float, float, float, float);

typedef struct pengvin_mesh_vertex {
    float x;
    float y;
    float u;
    float v;
    float r;
    float g;
    float b;
    float a;
} pengvin_mesh_vertex_t;

typedef struct pengvin_overlay {
    uint32_t size;
    uintptr_t ctx;
    float width;
    float height;
    pengvin_shape_fn rect;
    pengvin_outline_fn outline;
    pengvin_shape_fn line;
    void (*text)(
        uintptr_t ctx, float x, float y, pengvin_utf8_t text, float scale,
        float r, float g, float b, float a, int32_t align);
    void (*measure)(
        uintptr_t ctx, pengvin_utf8_t text, float scale, float *out_w, float *out_h);
    int32_t (*image)(
        uintptr_t ctx, pengvin_utf8_t path, float x, float y, float w, float h,
        float r, float g, float b, float a);
    void (*push_clip)(uintptr_t ctx, float x, float y, float w, float h);
    void (*pop_clip)(uintptr_t ctx);
    uint32_t (*canvas_create)(uintptr_t ctx, uint32_t width, uint32_t height);
    int32_t (*canvas_update)(
        uintptr_t ctx, uint32_t id, const uint8_t *rgba, size_t byte_len, uint32_t stride_bytes);
    int32_t (*canvas_draw)(
        uintptr_t ctx, uint32_t id, float x, float y, float w, float h,
        float r, float g, float b, float a);
    void (*canvas_destroy)(uintptr_t ctx, uint32_t id);
    int32_t (*image_add)(
        uintptr_t ctx, pengvin_utf8_t path, float x, float y, float w, float h,
        float r, float g, float b, float a);
    int32_t (*image_release)(uintptr_t ctx, pengvin_utf8_t path);
    int32_t (*image_load_memory)(
        uintptr_t ctx, uint64_t key, const uint8_t *bytes, size_t len,
        uint32_t *out_w, uint32_t *out_h);
    int32_t (*image_draw_memory)(
        uintptr_t ctx, uint64_t key, float x, float y, float w, float h,
        float r, float g, float b, float a, int32_t additive);
    int32_t (*image_release_memory)(uintptr_t ctx, uint64_t key);
    int32_t (*canvas_update_rect)(
        uintptr_t ctx, uint32_t id, uint32_t x, uint32_t y, uint32_t w, uint32_t h,
        const uint8_t *rgba, size_t byte_len, uint32_t stride_bytes);
    int32_t (*canvas_draw_add)(
        uintptr_t ctx, uint32_t id, float x, float y, float w, float h,
        float r, float g, float b, float a);
    void (*circle)(
        uintptr_t ctx, float cx, float cy, float radius,
        float r, float g, float b, float a, float thickness);
    void (*triangle)(
        uintptr_t ctx, float x0, float y0, float x1, float y1, float x2, float y2,
        float r, float g, float b, float a);
    void (*rect_gradient)(
        uintptr_t ctx, float x, float y, float w, float h, const float (*corners)[4]);
    void (*draw_mesh)(
        uintptr_t ctx, uint32_t canvas_id, const pengvin_mesh_vertex_t *vertices,
        size_t vertex_count, const uint32_t *indices, size_t index_count);
} pengvin_overlay_t;

/* --- Audio --- */

typedef void (*pengvin_pcm_tap_fn)(
    uintptr_t user, uint32_t rate, uint16_t channels, float *samples, size_t sample_count);

typedef struct pengvin_audio_api {
    uintptr_t ctx;
    bool (*clip_play_file)(uintptr_t ctx, uint32_t slot, pengvin_utf8_t path, float gain);
    bool (*clip_play_pcm)(
        uintptr_t ctx, uint32_t slot, uint32_t rate, uint16_t channels,
        const float *samples, size_t sample_count, float gain);
    void (*clip_set_volume)(uintptr_t ctx, uint32_t slot, float gain);
    void (*clip_stop)(uintptr_t ctx, uint32_t slot);
    bool (*clip_is_playing)(uintptr_t ctx, uint32_t slot);

    uint32_t (*stream_open)(uintptr_t ctx, uint32_t rate, uint16_t channels, float gain);
    size_t (*stream_write)(
        uintptr_t ctx, uint32_t handle, const float *samples, size_t sample_count);
    size_t (*stream_queued)(uintptr_t ctx, uint32_t handle);
    void (*stream_set_volume)(uintptr_t ctx, uint32_t handle, float gain);
    bool (*stream_set_paused)(uintptr_t ctx, uint32_t handle, bool paused);
    bool (*stream_flush)(uintptr_t ctx, uint32_t handle);
    void (*stream_close)(uintptr_t ctx, uint32_t handle);

    void (*spatial_set_listener)(uintptr_t ctx, float x, float y, float z, float yaw_rad);
    uint32_t (*spatial_play_at)(
        uintptr_t ctx, const float *samples, size_t sample_count, uint32_t rate,
        uint16_t channels, float x, float y, float z, float near_dist, float far_dist,
        float volume);
    bool (*spatial_move_voice)(uintptr_t ctx, uint32_t voice, float x, float y, float z);
    bool (*spatial_set_volume)(uintptr_t ctx, uint32_t voice, float volume);
    bool (*spatial_set_filter)(uintptr_t ctx, uint32_t voice, float cutoff_hz);
    bool (*spatial_stop_voice)(uintptr_t ctx, uint32_t voice);
    bool (*spatial_is_playing)(uintptr_t ctx, uint32_t voice);

    uint64_t (*register_apu_tap)(uintptr_t ctx, pengvin_pcm_tap_fn callback, uintptr_t user);
    bool (*unregister_apu_tap)(uintptr_t ctx, uint64_t handle);
} pengvin_audio_api_t;

/* --- Events & World --- */

typedef void (*pengvin_event_fn)(uintptr_t user, pengvin_utf8_t name, pengvin_utf8_t payload);

typedef struct pengvin_events_api {
    uintptr_t ctx;
    uint64_t (*subscribe)(
        uintptr_t ctx, pengvin_utf8_t name, pengvin_event_fn callback, uintptr_t user);
    bool (*unsubscribe)(uintptr_t ctx, uint64_t handle);
    bool (*emit)(uintptr_t ctx, pengvin_utf8_t name, pengvin_utf8_t payload, uint32_t flags);
} pengvin_events_api_t;

typedef struct pengvin_read_info {
    uint32_t size;
    uint32_t path_kind;
    uint32_t compression;
    uint64_t offset;
    uint64_t source_size;
    uint64_t destination_size;
    uint64_t destination;
    const uint8_t *name;
    size_t name_len;
} pengvin_read_info_t;

typedef struct pengvin_read_plan {
    uint32_t kind;
    uint64_t len;
    uint64_t cookie;
} pengvin_read_plan_t;

typedef struct pengvin_file_watcher {
    uint32_t size;
    uint64_t (*on_open)(uintptr_t user, const uint8_t *path, size_t path_len, uint64_t file_len);
    void (*on_close)(uintptr_t user, uint64_t token);
    pengvin_read_plan_t (*before_read)(
        uintptr_t user, uint64_t token, const pengvin_read_info_t *read);
    int64_t (*after_read)(
        uintptr_t user, uint64_t token, const pengvin_read_info_t *read,
        uint8_t *out, size_t out_len, size_t filled, uint64_t cookie);
    /* ABI v1.6, read when size covers it. Once per DirectStorage open of a file this watcher
       claimed: object is the file object the title gets back. On the opening thread. */
    void (*on_object)(uintptr_t user, uint64_t token, uintptr_t object);
} pengvin_file_watcher_t;
#define PENGVIN_FILE_WATCHER_SIZE_V1 40u
#define PENGVIN_FILE_WATCHER_SIZE_V1_6 48u

typedef void (*pengvin_vk_proc_fn)(void);
typedef pengvin_vk_proc_fn (*pengvin_vk_get_device_proc_addr_fn)(
    uintptr_t device, const char *name);

typedef struct pengvin_pre_upscale_frame {
    uint32_t size;
    uintptr_t device;
    uintptr_t physical_device;
    pengvin_vk_get_device_proc_addr_fn get_device_proc_addr;
    uintptr_t cmd;
    uint64_t color_image;
    uint32_t color_width;
    uint32_t color_height;
    uint64_t depth_image;
    uint64_t motion_image;
    uint64_t output_image;
} pengvin_pre_upscale_frame_t;

typedef void (*pengvin_pre_upscale_hook_fn)(
    uintptr_t user, const pengvin_pre_upscale_frame_t *frame);

typedef struct pengvin_world_api {
    uintptr_t ctx;
    uint64_t (*watch_files)(uintptr_t ctx, const pengvin_file_watcher_t *watcher, uintptr_t user);
    bool (*unwatch_files)(uintptr_t ctx, uint64_t handle);
    uint64_t (*register_vfs_override)(
        uintptr_t ctx, pengvin_utf8_t path_suffix, uint64_t file_offset,
        const uint8_t *data, size_t len);
    bool (*unregister_vfs_override)(uintptr_t ctx, uint64_t handle);
    uint64_t (*register_pre_upscale)(
        uintptr_t ctx, pengvin_pre_upscale_hook_fn callback, uintptr_t user);
    bool (*unregister_pre_upscale)(uintptr_t ctx, uint64_t handle);
} pengvin_world_api_t;

/* --- GPU Ext (ABI v1.1) --- */

typedef struct pengvin_external_overlay_frame {
    uint32_t width;
    uint32_t height;
    uint64_t generation;
    const uint8_t *rgba_ptr;
    size_t rgba_len;
    float placement[4];
} pengvin_external_overlay_frame_t;

typedef bool (*pengvin_external_overlay_provider_fn)(
    uintptr_t user,
    uint32_t width,
    uint32_t height,
    pengvin_external_overlay_frame_t *out_frame);

typedef void (*pengvin_card_grab_notify_fn)(uintptr_t user);

typedef void (*pengvin_card_grab_take_fn)(
    uintptr_t user,
    uint32_t seq,
    uint32_t width,
    uint32_t height,
    bool has_rect,
    const uint32_t (*rect)[4],
    const uint8_t *rgba_ptr,
    size_t rgba_len);

typedef void (*pengvin_custom_bc7_patch_fn)(
    uint8_t *rgba,
    size_t w,
    size_t h,
    size_t y0,
    size_t uv_w,
    size_t uv_h,
    uint64_t name_hash,
    uintptr_t user_data);

typedef struct pengvin_gpu_ext_api {
    uintptr_t ctx;
    void (*set_external_overlay)(
        uintptr_t ctx,
        pengvin_external_overlay_provider_fn provider,
        uintptr_t user);
    void (*card_grab_set_notify)(
        uintptr_t ctx,
        pengvin_card_grab_notify_fn cb,
        uintptr_t user);
    bool (*card_grab_last_extent)(uintptr_t ctx, uint32_t *out_w, uint32_t *out_h);
    void (*card_grab_request_cropped)(
        uintptr_t ctx,
        uint32_t seq,
        bool has_rect,
        const uint32_t (*rect)[4]);
    bool (*card_grab_has_ready)(uintptr_t ctx);
    bool (*card_grab_take_cropped)(
        uintptr_t ctx,
        pengvin_card_grab_take_fn cb,
        uintptr_t user);
    void (*tex_set_enabled)(uintptr_t ctx, bool on);
    bool (*tex_enabled)(uintptr_t ctx);
    bool (*tex_set_mask_colours_styled)(
        uintptr_t ctx,
        uint64_t name_hash,
        uint8_t zones_present,
        const uint8_t (*zones_rgb)[3][3],
        bool has_eye,
        const uint8_t (*eye_rgb)[3],
        uint8_t eye_style);
    bool (*tex_set_eye_scope)(uintptr_t ctx, uint8_t scope);
    bool (*tex_set_eye_colour)(
        uintptr_t ctx,
        uint8_t lead,
        bool has_rgb,
        const uint8_t (*rgb)[3]);
    bool (*tex_set_player_eye)(uintptr_t ctx, bool has_rgb, const uint8_t (*rgb)[3]);
    uint64_t (*tex_private_eye_texture)(uintptr_t ctx);
    void (*tex_register_custom_bc7)(
        uintptr_t ctx,
        uint64_t name_hash,
        float v_min,
        float v_max,
        pengvin_custom_bc7_patch_fn patch,
        uintptr_t user_data);
    bool (*tex_bump_custom_bc7)(uintptr_t ctx, uint64_t name_hash);
} pengvin_gpu_ext_api_t;

/* --- ABI v1.2: fibers, drawing from the tick, input and native extras --- */

typedef void (*pengvin_fiber_fn)(uintptr_t user);

typedef struct pengvin_fibers_api {
    uintptr_t ctx;
    /* Starts entry(user) on its own stack, resumed on the script thread each tick; 0 when refused. */
    uint64_t (*spawn)(uintptr_t ctx, pengvin_fiber_fn entry, uintptr_t user);
    bool (*cancel)(uintptr_t ctx, uint64_t handle);
    /* From inside a fiber: yield for at least ms (0 = next tick). False outside a fiber. */
    bool (*wait)(uintptr_t ctx, double ms);
} pengvin_fibers_api_t;

/* Drawn from the tick or a fiber, shown on the next overlay frames; each tick replaces the last. */
typedef struct pengvin_draw2d_api {
    uintptr_t ctx;
    void (*rect)(uintptr_t ctx, float x, float y, float w, float h, uint32_t rgba);
    void (*line)(uintptr_t ctx, float x0, float y0, float x1, float y1, float thickness, uint32_t rgba);
    void (*circle)(uintptr_t ctx, float cx, float cy, float radius, uint32_t rgba);
    /* align: 0 left, 1 centre, 2 right. */
    void (*text)(uintptr_t ctx, pengvin_utf8_t text, float x, float y, float scale, uint32_t rgba, int32_t align);
    int32_t (*create_texture)(uintptr_t ctx, pengvin_utf8_t path);
    int32_t (*create_texture_memory)(uintptr_t ctx, const uint8_t *data, size_t len);
    bool (*release_texture)(uintptr_t ctx, int32_t id);
    void (*draw_image)(uintptr_t ctx, int32_t id, float x, float y, float w, float h, float alpha);
    void (*draw_image_add)(uintptr_t ctx, int32_t id, float x, float y, float w, float h, uint32_t rgba);
} pengvin_draw2d_api_t;

typedef struct pengvin_input_ext_api {
    uintptr_t ctx;
    /* Keeps vk from the title for this frame. */
    void (*block_key)(uintptr_t ctx, uint8_t vk);
    bool (*inject_key)(uintptr_t ctx, uint8_t vk, bool down);
    void (*set_want_text)(uintptr_t ctx, bool want);
    size_t (*drain_typed)(uintptr_t ctx, uint32_t *out, size_t cap);
    bool (*focus_held)(uintptr_t ctx);
    /* While on, pad buttons and triggers also reach on_key as PENGVIN_VK_GAMEPAD_* edges. */
    void (*set_pad_keys)(uintptr_t ctx, bool on);
} pengvin_input_ext_api_t;

typedef struct pengvin_natives_ext_api {
    uintptr_t ctx;
    size_t (*count)(uintptr_t ctx);
    /* Name of native hash into out (no NUL); returns its full length, 0 when unknown. */
    size_t (*name_of)(uintptr_t ctx, uint64_t hash, uint8_t *out, size_t cap);
    /* Up to cap match addresses into out; returns the total number of matches. */
    size_t (*find_pattern_all)(uintptr_t ctx, uintptr_t start, size_t len, pengvin_utf8_t pattern, uintptr_t *out, size_t cap);
} pengvin_natives_ext_api_t;

/* --- Texture layers (ABI v1.3) --- */

/* A picture for every RGBA8 texture of exactly width x height the title draws or copies into. */
typedef struct pengvin_texture_layer {
    uint32_t size; /* sizeof(pengvin_texture_layer_t) */
    uint32_t width;
    uint32_t height;
    uint32_t box_count; /* 0 lays the whole picture */
    /* width * height * 4 bytes, top row first, in the texture's own encoding; copied by set. */
    const uint8_t *rgba;
    size_t rgba_len;
    /* The parts laid, as left, top, right, bottom. */
    const uint32_t (*boxes)[4];
} pengvin_texture_layer_t;

typedef struct pengvin_texture_layers_api {
    uintptr_t ctx;
    /* Lays layer each time the title is done with such a texture; false when refused. */
    bool (*set)(uintptr_t ctx, const pengvin_texture_layer_t *layer);
    bool (*clear)(uintptr_t ctx, uint32_t width, uint32_t height);
    /* How often the layer was laid; stays 0 while the title has no such texture. */
    uint64_t (*laid)(uintptr_t ctx, uint32_t width, uint32_t height);
} pengvin_texture_layers_api_t;

/* --- ABI v1.4: screens and programs --- */

/* A screen is a picture the title draws by itself at a given size (the in-game phone's 512x1024
   screen, for one). A watcher names a size; for every screen of that size it can read a region
   back and paint pixels over what the title drew, when the title stops drawing into it. A read
   sees what the title drew, without paints. A screen is named by a nonzero id that stays the same
   while the title keeps the picture. */
#define PENGVIN_SCREEN_WATCHER_SIZE_V1_4 40u
#define PENGVIN_SCREEN_PAINT_SIZE_V1_4 64u
/* The pixels are laid over the picture by their alpha, in place of replacing it. */
#define PENGVIN_SCREEN_PAINT_BLEND 1u
#define PENGVIN_SCREEN_PAINT_MOST_POINTS 16u

/* A read is done: rgba is the region's rows, read_width * 4 bytes each, valid for the call only.
   Called on a thread of its own, never a title thread. */
typedef void (*pengvin_screen_read_fn)(uintptr_t user, uint64_t screen, const uint8_t *rgba, size_t len);

typedef struct pengvin_screen_watcher {
    uint32_t size; /* sizeof(pengvin_screen_watcher_t) */
    uint32_t width;
    uint32_t height;
    /* The region read back; a zero read_width reads nothing. */
    uint32_t read_x;
    uint32_t read_y;
    uint32_t read_width;
    uint32_t read_height;
    /* The least time between two reads of one screen. */
    uint32_t read_every_ms;
    pengvin_screen_read_fn on_read;
} pengvin_screen_watcher_t;

/* Each of red, green and blue within tolerance of colour. */
typedef struct pengvin_screen_point {
    uint32_t x;
    uint32_t y;
    uint8_t colour[3];
    uint8_t tolerance;
} pengvin_screen_point_t;

typedef struct pengvin_screen_paint {
    uint32_t size; /* sizeof(pengvin_screen_paint_t) */
    uint32_t x;
    uint32_t y;
    uint32_t width; /* 0, or null pixels, stops painting on screen */
    uint32_t height;
    uint32_t stride; /* at least width * 4 */
    uint64_t screen; /* an id from a read, or 0 for every screen of the watcher's size */
    const uint8_t *pixels;
    uint32_t flags; /* PENGVIN_SCREEN_PAINT_BLEND, or 0 */
    /* Shown only while at least when_needed of the when_count points have their colour in the
       title's own picture of that frame; 0 needed shows it always. */
    uint32_t when_needed;
    uint32_t when_count; /* at most PENGVIN_SCREEN_PAINT_MOST_POINTS */
    const pengvin_screen_point_t *when;
} pengvin_screen_paint_t;

typedef struct pengvin_screens_api {
    uintptr_t ctx;
    /* Copies watcher; a nonzero handle, or 0 if refused. */
    uint64_t (*watch)(uintptr_t ctx, const pengvin_screen_watcher_t *watcher, uintptr_t user);
    /* Removes one of this mod's watchers and its paints; removed at shutdown too. */
    bool (*unwatch)(uintptr_t ctx, uint64_t handle);
    /* Sets what one of this mod's watchers paints on a screen; the pixels are copied. */
    bool (*paint)(uintptr_t ctx, uint64_t handle, const pengvin_screen_paint_t *paint);
} pengvin_screens_api_t;

/* Programs started from a helper that began before the card opened, so a program does not wait
   on the card. They hold only the descriptors they are given, and are cut off from the network as
   the title is unless they ask for it with PENGVIN_PROGRAM_NETWORK, which only a mod whose
   mod.toml says network = true may do. */
#define PENGVIN_PROGRAM_RUN_SIZE_V1_4 32u
#define PENGVIN_PROGRAM_STARTED_SIZE_V1_4 48u
#define PENGVIN_PROGRAM_RUN_MOST_EXTRA 8u
#define PENGVIN_PROGRAM_NETWORK 1u

typedef struct pengvin_program_run {
    uint32_t size; /* sizeof(pengvin_program_run_t) */
    uint32_t argc; /* the program, found on PATH, then its arguments */
    const char *const *argv;
    int32_t input; /* the program's input, lent for the call, or -1 */
    uint32_t extra; /* outputs past its errors, at most PENGVIN_PROGRAM_RUN_MOST_EXTRA: fds 3 on */
    uint32_t flags; /* PENGVIN_PROGRAM_NETWORK, or 0 */
} pengvin_program_run_t;

typedef struct pengvin_program_started {
    uint32_t size; /* sizeof(pengvin_program_started_t), set by the caller */
    uint32_t pid;
    int32_t output; /* read ends, the caller's to close */
    int32_t errors;
    int32_t extra[8]; /* the first `extra` are set */
} pengvin_program_started_t;

typedef struct pengvin_programs_api {
    uintptr_t ctx;
    /* 0, or an errno: EINVAL refused, ENOENT not found, ENOSYS no helper, EACCES the network
       without network = true in mod.toml, ENETUNREACH no network to give. */
    int32_t (*run)(uintptr_t ctx, const pengvin_program_run_t *run, pengvin_program_started_t *started);
} pengvin_programs_api_t;

/* --- ABI v1.5: console commands --- */

/* On the title thread, reply exactly once before returning. argv and reply_ctx are borrowed
   for this call only. The host copies the UTF-8 result or error message (up to 64 KiB) synchronously. */
typedef void (*pengvin_command_reply_fn)(uintptr_t reply_ctx, bool ok, pengvin_utf8_t text);
typedef void (*pengvin_command_fn)(uintptr_t user, const pengvin_utf8_t *argv, size_t argc,
                                   pengvin_command_reply_fn reply, uintptr_t reply_ctx);

typedef struct pengvin_command_desc {
    uint32_t size;
    pengvin_utf8_t name; /* local action, 128 bytes, [A-Za-z0-9_-]+ as for the mod id */
    pengvin_utf8_t help; /* one line, up to 1024 bytes */
    pengvin_utf8_t arguments; /* JSON array of objects with name and type, up to 16 KiB */
    pengvin_command_fn callback;
    uintptr_t user;
    /* Optional. On success, called once on rollback or before shutdown, after callbacks finish. */
    void (*release)(uintptr_t user);
} pengvin_command_desc_t;

/* --- ABI v1.6: the session, memory regions, detour chains, code near the title, more input,
   the pause menu --- */

/* The title's own paths and the end of the session. */
typedef struct pengvin_session_api {
    uintptr_t ctx;
    /* Ends the title as the pause menu's Exit Game does: PengVIn saves its settings, the title
       suspends, mods get shutdown, and the process ends. Any thread; returns at once. true when
       accepted or an exit is already under way; false during pengvin_mod_entry or on a host that
       cannot end the title. */
    bool (*request_exit)(uintptr_t ctx);
    /* Frees a canvas this mod made, from any thread, outside an overlay pass: it is gone from the
       next pass on, before any mod draws. false when id is not a live canvas of this mod. PengVIn
       also frees every canvas a mod still holds when the mod closes. */
    bool (*canvas_release)(uintptr_t ctx, uint32_t id);
    /* A host path to the path the title opens it by (as G:\... inside the title's folder, else
       Z:\...). Returns the full UTF-8 length without the NUL, writing at most cap - 1 bytes and a
       NUL; 0 for a relative, empty or invalid path. Any thread. */
    size_t (*to_title_path)(uintptr_t ctx, pengvin_utf8_t host_path, uint8_t *out, size_t cap);
    /* A path the title would open to the host file it reaches, resolved as the title's CreateFileW
       does; same return as to_title_path, and 0 when nothing is there. Any thread. */
    size_t (*to_host_path)(uintptr_t ctx, pengvin_utf8_t title_path, uint8_t *out, size_t cap);
} pengvin_session_api_t;

/* VirtualQuery's states, types and owners, in Win32 values. */
#define PENGVIN_MEM_COMMIT 0x1000u
#define PENGVIN_MEM_RESERVE 0x2000u
#define PENGVIN_MEM_FREE 0x10000u
#define PENGVIN_MEM_PRIVATE 0x20000u
#define PENGVIN_MEM_MAPPED 0x40000u
#define PENGVIN_MEM_IMAGE 0x1000000u
#define PENGVIN_REGION_OWNER_TITLE 1u /* the title's own reservations (VirtualAlloc, views) */
#define PENGVIN_REGION_OWNER_IMAGE 2u /* the title's image, host libraries, PengVIn's stubs */
#define PENGVIN_REGION_OWNER_HOST 3u /* any other memory: the heap, mappings, stacks */

typedef struct pengvin_memory_region {
    uint32_t size; /* set by the caller: sizeof(pengvin_memory_region_t) */
    uint32_t owner; /* PENGVIN_REGION_OWNER_*, 0 when free */
    uintptr_t base; /* the page holding the address */
    /* The start of the reservation, image or mapping; 0 when free. Neighbouring host mappings
       of the same kind may be one mapping. */
    uintptr_t allocation_base;
    uint64_t region_size; /* from base to the end of the run alike in state, protect and type */
    uint32_t state; /* PENGVIN_MEM_COMMIT, _RESERVE or _FREE */
    uint32_t protect; /* PAGE_*; 0 unless committed */
    uint32_t allocation_protect; /* PAGE_* */
    uint32_t kind; /* VirtualQuery's Type: PENGVIN_MEM_PRIVATE, _MAPPED or _IMAGE; 0 when free */
} pengvin_memory_region_t;

typedef struct pengvin_regions_api {
    uintptr_t ctx;
    /* VirtualQuery over the whole process: the title's memory as the title's VirtualQuery sees
       it, and every other mapping as Windows would show it. Any thread except inside
       code.patch_paused. false only when out is NULL, out->size is below 48, or addr is past
       user space; an unmapped address is a PENGVIN_MEM_FREE answer. */
    bool (*query)(uintptr_t ctx, uintptr_t addr, pengvin_memory_region_t *out);
} pengvin_regions_api_t;

/* Detour chains: any number of mods hook one function; the newest runs first and its original
   calls the one before it. install_detour still holds a function alone. */
#define PENGVIN_HOOK_OK 0u
#define PENGVIN_HOOK_INVALID 1u /* bad desc, target not title code, or detour not executable */
#define PENGVIN_HOOK_BYTES_DIFFER 2u /* expected does not match the function's own bytes */
#define PENGVIN_HOOK_UNSUPPORTED 3u /* the first instructions cannot be moved */
#define PENGVIN_HOOK_NO_MEMORY 4u /* no memory within reach of the target */
#define PENGVIN_HOOK_BUSY 5u /* the jump could not be written or restored now */
#define PENGVIN_HOOK_TAKEN 6u /* install_detour holds it, or another hook covers its bytes */
#define PENGVIN_HOOK_NOT_FOUND 7u /* no such handle or detour of this mod */

typedef struct pengvin_detour_desc {
    uint32_t size; /* sizeof(pengvin_detour_desc_t) */
    uint32_t flags; /* 0 */
    uintptr_t target;
    const uint8_t *expected; /* NULL, or expected_len bytes the function starts with */
    size_t expected_len; /* 0, or 5 to 32 */
    uintptr_t detour; /* Win64 code */
    uintptr_t *out_original; /* optional, 8-aligned: set before the detour goes live */
} pengvin_detour_desc_t;

typedef struct pengvin_detours_api {
    uintptr_t ctx;
    /* PENGVIN_HOOK_*; on OK *out_handle names the link. The original stays callable for the
       life of the process. Any thread. */
    uint32_t (*install)(uintptr_t ctx, const pengvin_detour_desc_t *desc, uint64_t *out_handle);
    /* Unlinks; never fails for a live handle. The function's bytes come back with the last link. */
    uint32_t (*remove)(uintptr_t ctx, uint64_t handle);
    /* Off: calls skip this link and go on down the chain; a call already inside finishes. */
    uint32_t (*set_enabled)(uintptr_t ctx, uint64_t handle, bool enabled);
    /* The same for this mod's install_detour detour on target. */
    uint32_t (*set_target_enabled)(uintptr_t ctx, uintptr_t target, bool enabled);
} pengvin_detours_api_t;

/* Code a mod builds near the title, and patches made with every other title thread stopped. */
#define PENGVIN_CODE_OK 0u
#define PENGVIN_CODE_INVALID 1u
#define PENGVIN_CODE_MISMATCH 2u /* expected bytes differ; nothing was written */
#define PENGVIN_CODE_BUSY 3u /* a thread stayed inside a patch, or threads did not stop in time */
#define PENGVIN_CODE_FAILED 4u /* the protection change was refused */
#define PENGVIN_CODE_PATCH_MAX 64u

typedef struct pengvin_code_patch {
    uint32_t size; /* sizeof(pengvin_code_patch_t) */
    uint32_t len; /* 1 to PENGVIN_CODE_PATCH_MAX */
    uintptr_t addr; /* in the title's image or one of this mod's near blocks */
    const uint8_t *expected; /* NULL, or len bytes the site must hold */
    const uint8_t *bytes; /* len bytes to write */
    uint8_t *out_previous; /* NULL, or len bytes: what the site held */
} pengvin_code_patch_t;

typedef struct pengvin_code_api {
    uintptr_t ctx;
    /* Zeroed whole pages, every byte within rel32 reach of every byte of the title's image.
       access: PAGE_READWRITE (4) or PAGE_EXECUTE_READWRITE (0x40). 0 on failure. Any thread. */
    uintptr_t (*near_alloc)(uintptr_t ctx, size_t len, uint32_t access);
    /* Pages inside one of this mod's blocks: PAGE_READWRITE, PAGE_EXECUTE_READ or
       PAGE_EXECUTE_READWRITE. */
    bool (*near_protect)(uintptr_t ctx, uintptr_t addr, size_t len, uint32_t access);
    /* A block's base, once nothing can run in it any more. */
    bool (*near_free)(uintptr_t ctx, uintptr_t addr);
    /* Stops every other title thread. While any thread is inside a patch, lets them run, yields
       and tries again, up to attempts times (then BUSY). Otherwise checks every expected
       (MISMATCH writes nothing), writes every patch and lets the threads run. Any thread. */
    uint32_t (*patch_paused)(
        uintptr_t ctx, const pengvin_code_patch_t *patches, size_t count, uint32_t attempts);
    /* RtlAddFunctionTable and RtlDeleteFunctionTable for code in this mod's near blocks, every
       entry's code in the same block; the entries and their unwind data stay in place until
       deleted. Deleted when the mod closes, and by near_free of a block holding its code, its
       entries or their unwind data. */
    bool (*add_function_table)(uintptr_t ctx, const void *functions, uint32_t count, uint64_t base);
    bool (*delete_function_table)(uintptr_t ctx, const void *functions);
} pengvin_code_api_t;

/* Mouse buttons held, in on_mouse's bit order. */
#define PENGVIN_MOUSE_LEFT (1u << 0)
#define PENGVIN_MOUSE_RIGHT (1u << 1)
#define PENGVIN_MOUSE_MIDDLE (1u << 2)
#define PENGVIN_MOUSE_X1 (1u << 3)
#define PENGVIN_MOUSE_X2 (1u << 4)

/* Pad buttons the title never sees. */
#define PENGVIN_PAD_EXTRA_GUIDE (1u << 0) /* Guide, PS or Home */
#define PENGVIN_PAD_EXTRA_TOUCHPAD (1u << 1) /* the touchpad's click */
/* The pad's own Back, View, Create or Share button, before PengVIn makes the touchpad View. */
#define PENGVIN_PAD_EXTRA_CREATE (1u << 2)

#define PENGVIN_POINTER_IN_WINDOW (1u << 0)
#define PENGVIN_POINTER_IN_PICTURE (1u << 1)

typedef struct pengvin_pointer_view {
    uint32_t size; /* set by the caller: sizeof(pengvin_pointer_view_t) */
    uint32_t flags; /* PENGVIN_POINTER_IN_* */
    /* The pointer in the window as a fraction of its width and height, not clamped. */
    float x;
    float y;
    /* The title's picture in the window: left, top, right, bottom, as fractions. */
    float picture[4];
} pengvin_pointer_view_t;

typedef struct pengvin_input_more_api {
    uintptr_t ctx;
    /* PENGVIN_MOUSE_* held now; 0 while the window is unfocused or the mouse is off. Any thread. */
    uint32_t (*mouse_buttons)(uintptr_t ctx);
    /* PENGVIN_PAD_EXTRA_* held on slot; 0 without a pad. Any thread. */
    uint32_t (*pad_extras)(uintptr_t ctx, uint32_t slot);
    /* Where the pointer is over the whole window, black bars included. false exactly when
       input.pointer_pos is, or when out->size is below 32. Any thread. */
    bool (*pointer_view)(uintptr_t ctx, pengvin_pointer_view_t *out);
    /* Shakes slot's motors (low the heavy left one, high the light right one, as XInputSetState)
       for duration_ms, at most 10 s; 0 ms stops this mod's shaking. Each motor runs at the most
       the title or any mod asks; scaled by the player's rumble strength. Any thread. */
    bool (*rumble)(uintptr_t ctx, uint32_t slot, uint16_t low, uint16_t high, uint32_t duration_ms);
} pengvin_input_more_api_t;

/* Whose row of the title's pause menu a UI node is. */
#define PENGVIN_PAUSE_ROW_TITLE 0u /* the title's own, or a row nobody claimed */
#define PENGVIN_PAUSE_ROW_HOST 1u /* PengVIn's own rows */
#define PENGVIN_PAUSE_ROW_THIS 2u /* claimed by the calling mod */
#define PENGVIN_PAUSE_ROW_OTHER 3u /* claimed by another mod */

typedef struct pengvin_pause_menu_api {
    uintptr_t ctx;
    /* row is the address of the row's UI node. Any thread; meaningful while the pause page is up. */
    uint32_t (*row_owner)(uintptr_t ctx, uintptr_t row);
    /* Claims a row until the pause page closes; false when it is PengVIn's or another mod's. */
    bool (*claim_row)(uintptr_t ctx, uintptr_t row);
} pengvin_pause_menu_api_t;

/* Watching the title's calls of one native from its scripts. On the script thread, inside the
   call; args and results are the native's own. */
typedef bool (*pengvin_native_pre_fn)(uintptr_t user, uint64_t hash, const uint64_t *args,
                                      uint32_t argc, uint64_t *results); /* true: skip the native */
typedef void (*pengvin_native_post_fn)(uintptr_t user, uint64_t hash, const uint64_t *args,
                                       uint32_t argc, const uint64_t *results);

typedef struct pengvin_native_watch_desc {
    uint32_t size; /* sizeof(pengvin_native_watch_desc_t) */
    uint64_t hash;
    pengvin_native_pre_fn pre; /* either may be NULL */
    pengvin_native_post_fn post;
    uintptr_t user;
} pengvin_native_watch_desc_t;

typedef struct pengvin_native_watch_api {
    uintptr_t ctx;
    /* A nonzero handle, or 0 when refused (unknown hash). Any thread. A watch set while mods load
       ends, and its handle with it, when another mod changes the script interpreter so that nothing
       can be watched. */
    uint64_t (*watch)(uintptr_t ctx, const pengvin_native_watch_desc_t *desc);
    /* Returns once no callback of the watch runs. Not from inside one of its callbacks. */
    bool (*unwatch)(uintptr_t ctx, uint64_t handle);
} pengvin_native_watch_api_t;

#define PENGVIN_WINDOW_FOCUSED (1u << 0)
#define PENGVIN_WINDOW_VISIBLE (1u << 1)
#define PENGVIN_WINDOW_OCCLUDED (1u << 2)
#define PENGVIN_WINDOW_OCCLUSION_KNOWN (1u << 3)

typedef struct pengvin_keyboard_api {
    uintptr_t ctx;
    /* The text the player's keyboard layout types for vk with PENGVIN_MOD_* modifiers held:
       its full UTF-8 length, writing at most cap bytes (no NUL); 0 for none or a dead key. */
    size_t (*key_text)(uintptr_t ctx, uint8_t vk, uint8_t modifiers, uint8_t *out, size_t cap);
    /* MapVirtualKey(vk, MAPVK_VK_TO_VSC_EX); 0 for none. */
    uint32_t (*scan_code)(uintptr_t ctx, uint8_t vk);
    /* PENGVIN_WINDOW_* of the title's window. */
    uint32_t (*window_state)(uintptr_t ctx);
} pengvin_keyboard_api_t;

typedef struct pengvin_host_net_api {
    uintptr_t ctx;
    /* A TCP socket listening on the machine's own 127.0.0.1:port, outside the title's network.
       The descriptor (O_NONBLOCK, O_CLOEXEC; the mod's, closed by PengVIn when the mod closes)
       or -errno: -EACCES without network = true in mod.toml, -EADDRINUSE, -EINVAL, -ENOSYS
       with no helper. Port 0 picks a free one; *out_port, when not NULL, gets the bound port. */
    int32_t (*listen_host_loopback)(uintptr_t ctx, uint16_t port, uint32_t backlog, uint16_t *out_port);
} pengvin_host_net_api_t;

/* pengvin_http_answer_t.flags: the body was longer than the request's body_cap and is cut there. */
#define PENGVIN_HTTP_TRUNCATED (1u << 0)
/* The most body bytes a request may keep. */
#define PENGVIN_HTTP_MOST_BODY (16u << 20)
/* The longest a request may take. */
#define PENGVIN_HTTP_MOST_TIMEOUT_MS 120000u
/* The most GETs one mod may have waiting at once. */
#define PENGVIN_HTTP_MOST_WAITING 16u

/* What a GET came to. Lent to done for the call only. */
typedef struct pengvin_http_answer {
    /* 0, or -errno: -ETIMEDOUT (timeout_ms or connect_timeout_ms ran out), -EHOSTUNREACH (the
       host's name did not resolve), -ECONNREFUSED, -ECONNRESET (the connection dropped or the
       server answered nothing), -EPROTO (TLS, the certificate, a redirect off HTTPS, or a reply
       that is not HTTP), -ELOOP (more than 10 redirects), -ENOSYS (no curl on the machine),
       -EIO otherwise. */
    int32_t error;
    /* The status of the last response, redirects followed (any status, 200 or not); 0 when error
       is not 0. */
    uint32_t status;
    uint32_t flags; /* PENGVIN_HTTP_* */
    uint32_t reserved;
    const uint8_t *body; /* the body as received (not decompressed: none is asked for) */
    uint64_t len;
} pengvin_http_answer_t;

typedef struct pengvin_http_get {
    uint32_t size; /* set by the caller: sizeof(pengvin_http_get_t) */
    /* The whole request, redirects included: 1 to PENGVIN_HTTP_MOST_TIMEOUT_MS. */
    uint32_t timeout_ms;
    /* Resolving the host's name and connecting: 1 to timeout_ms; 0 means timeout_ms. */
    uint32_t connect_timeout_ms;
    uint32_t reserved; /* 0 */
    /* An https:// URL, at most 8 KiB. Redirects are followed, HTTPS only, at most 10. */
    pengvin_utf8_t url;
    /* Request headers as "Name: value" lines, each ended by "\r\n" or "\n", at most 16 KiB;
       empty for none. Nothing else is sent but Host and, unless given here, an Accept of any
       type: no User-Agent unless given here. */
    pengvin_utf8_t headers;
    /* The most body bytes kept: 1 to PENGVIN_HTTP_MOST_BODY. A longer body is cut there, flagged
       PENGVIN_HTTP_TRUNCATED, and the transfer stops there. */
    uint64_t body_cap;
    /* Called once with the answer, on a PengVIn thread of its own (never a title thread), unless
       cancelled first or the mod closes. handle is what get returned. */
    void (*done)(uintptr_t user, int64_t handle, const pengvin_http_answer_t *answer);
    uintptr_t user;
} pengvin_http_get_t;

/* HTTPS GETs, made outside the title's network by PengVIn's helper with curl, as PengVIn makes its
   own requests. Only for a mod whose mod.toml says network = true. */
typedef struct pengvin_http_api {
    uintptr_t ctx;
    /* Starts a GET: its handle (above 0), or -errno: -EACCES without network = true in mod.toml,
       -EINVAL for a request out of bounds (size, URL not https:// or not printable ASCII, a
       header line not "Name: value", a time or cap out of range, done NULL, reserved not 0),
       -EAGAIN with PENGVIN_HTTP_MOST_WAITING waiting already, -ENOSYS with no helper,
       -ECANCELED once the mod is closing (from its shutdown or a thread still running). The
       request's strings are copied before it returns. Any thread. */
    int64_t (*get)(uintptr_t ctx, const pengvin_http_get_t *request);
    /* Cancels a GET: the transfer stops, and done is not called once this returns (if done is
       running on another thread, this waits for it; from inside done it does not wait). Unknown,
       answered or another mod's handles are ignored. Every GET of a mod is cancelled when it
       closes. Any thread. */
    void (*cancel)(uintptr_t ctx, int64_t handle);
} pengvin_http_api_t;

/* A mod's own blobs in the title's save containers, kept beside the title's. A blob name is
   1 to 64 printable ASCII characters; each mod's names are its own, and the title never sees
   them. */
#define PENGVIN_SAVE_BLOB_MOST 65536u
#define PENGVIN_SAVE_ABSENT (-1)
#define PENGVIN_SAVE_FAILED (-2)

/* Lent for one watcher callback. */
typedef struct pengvin_save_blobs {
    uintptr_t ctx;
    /* The blob's full length, writing at most cap bytes; PENGVIN_SAVE_ABSENT or _FAILED. */
    int64_t (*read)(uintptr_t ctx, pengvin_utf8_t name, uint8_t *out, size_t cap);
    /* In on_write only: joins the title's update. false for a bad name or too large a blob. */
    bool (*write)(uintptr_t ctx, pengvin_utf8_t name, const uint8_t *data, size_t len);
    bool (*erase)(uintptr_t ctx, pengvin_utf8_t name);
    /* Whether the title's own read or update names this blob: in on_read, a blob it asked for
       (a read asking for no names asks for all); in on_write, one it writes or erases. */
    bool (*title_touches)(uintptr_t ctx, pengvin_utf8_t name);
} pengvin_save_blobs_t;

typedef struct pengvin_save_watcher {
    uint32_t size; /* sizeof(pengvin_save_watcher_t) */
    /* The title is about to read blobs from container. */
    void (*on_read_begins)(uintptr_t user, pengvin_utf8_t container);
    /* The title has read blobs from container; blobs reads this mod's own from it. */
    void (*on_read)(uintptr_t user, pengvin_utf8_t container, const pengvin_save_blobs_t *blobs);
    /* The title submits an update of container; blobs' writes and erases join it. */
    void (*on_write)(uintptr_t user, pengvin_utf8_t container, const pengvin_save_blobs_t *blobs);
    /* After on_write: whether the title's submit of that update was accepted. */
    void (*on_write_done)(uintptr_t user, pengvin_utf8_t container, bool accepted);
} pengvin_save_watcher_t;

typedef struct pengvin_saves_api {
    uintptr_t ctx;
    /* Callbacks run on the title thread doing the save work. A nonzero handle, or 0. */
    uint64_t (*watch)(uintptr_t ctx, const pengvin_save_watcher_t *watcher, uintptr_t user);
    bool (*unwatch)(uintptr_t ctx, uint64_t handle);
    /* Reads one blob from container now, outside the title's own reads; may wait on the disk.
       As pengvin_save_blobs_t's read. Any thread. */
    int64_t (*read_now)(uintptr_t ctx, pengvin_utf8_t container, pengvin_utf8_t name,
                        uint8_t *out, size_t cap);
} pengvin_saves_api_t;

/* More about hooked functions. */
typedef struct pengvin_detours_more_api {
    uintptr_t ctx;
    /* The title's own bytes at target..target + len, as its executable holds them once relocated
       (read from the file, not from memory): the same whatever jumps, detour chains, PengVIn's own
       hooks or patches are written there now. false when out is NULL, len is 0, the range is not
       all inside the title's image, or its executable cannot be read. May read the disk. Any
       thread. */
    bool (*original_bytes)(uintptr_t ctx, uintptr_t target, uint8_t *out, size_t len);
} pengvin_detours_more_api_t;

/* The most points one window.sample_shown call reads. */
#define PENGVIN_SAMPLE_SHOWN_MAX 64u

/* A pixel of the title window, from its top left. */
typedef struct pengvin_window_point {
    int32_t x;
    int32_t y;
} pengvin_window_point_t;

/* The title window. */
typedef struct pengvin_window_api {
    uintptr_t ctx;
    /* Asks the pointer hidden over the title window (true) or no longer (false), as the title's
       own window hides it over its client area while a pad plays. Hidden while any mod asks it
       hidden and no mod asks it visible with input.set_cursor_visible: visible wins. Outside the
       window the pointer is never hidden; while PengVIn's mouse look holds the pointer it is
       hidden anyway. Cleared when the mod closes. Takes effect at PengVIn's next pointer poll.
       Any thread. */
    void (*set_cursor_hidden)(uintptr_t ctx, bool hidden);
    /* Reads what the window shows of the title at count points (at most
       PENGVIN_SAMPLE_SHOWN_MAX) given in window pixels: the window is *out_width x *out_height
       pixels, as presented to it. out_rgba gets 4 bytes per point, in order: 8-bit sRGB red, green
       and blue with alpha 255 where the point shows the title's picture, or 0, 0, 0, 0 where it
       falls in the black bars around it. What is read is the title's own frame with its own UI,
       composed as PengVIn presents it and as PengVIn's screenshots see it (an HDR picture mapped
       to SDR), at the frame's own size: each point reads the frame pixel under its centre, not
       the window's scaled blend. PengVIn's splash, HUD and mods' overlays drawn over the picture
       are not in it.
       count 0 answers the window's size alone, at once. Otherwise blocks the calling thread until
       PengVIn's next present has been read back, about one to two frames; false after 1 s with no
       present. Costs nothing while no mod calls it; each call composes the title's picture once on
       the GPU at its own size and reads back count pixels.
       false when points or out_rgba is NULL with count > 0, count is above
       PENGVIN_SAMPLE_SHOWN_MAX, a point is outside the window, the window changed size before the
       present read it, nothing was presented yet, or it is called on one of the title's threads or
       from a callback on the thread handing the title's work and presents to the GPU (it would
       wait for itself). out_width and out_height may be NULL; written only on true. Any other
       thread. */
    bool (*sample_shown)(uintptr_t ctx, const pengvin_window_point_t *points, uint32_t count,
                         uint8_t *out_rgba, uint32_t *out_width, uint32_t *out_height);
} pengvin_window_api_t;

/* --- ABI v1.7: apps on the in-game phone --- */

/* The phone's screen, in pixels, and the largest side of an icon. */
#define PENGVIN_PHONE_SCREEN_WIDTH 512u
#define PENGVIN_PHONE_SCREEN_HEIGHT 1024u
#define PENGVIN_PHONE_ICON_MOST 512u

/* What was pressed, whatever it was pressed on: a pad's arrows, A, B, X and Y; the arrow keys, Enter,
   Escape or Backspace, Space and Tab; a mouse's left and right button. A pad's left stick and WASD are
   arrows too unless the player walks with them. */
#define PENGVIN_PHONE_UP 1u
#define PENGVIN_PHONE_DOWN 2u
#define PENGVIN_PHONE_LEFT 4u
#define PENGVIN_PHONE_RIGHT 8u
#define PENGVIN_PHONE_ACCEPT 16u
#define PENGVIN_PHONE_BACK 32u
#define PENGVIN_PHONE_FIRST 64u
#define PENGVIN_PHONE_SECOND 128u

/* Why an app closed. */
#define PENGVIN_PHONE_CLOSED_BACK 0u /* Back, or close */
#define PENGVIN_PHONE_CLOSED_AWAY 1u /* the phone was put away */
#define PENGVIN_PHONE_CLOSED_UNDRAWN 2u /* its screen is no longer drawn */
#define PENGVIN_PHONE_CLOSED_MENU 3u /* a menu came up */
#define PENGVIN_PHONE_CLOSED_CALL 4u /* a call came in */

#define PENGVIN_PHONE_APP_SIZE_V1_7 120u
#define PENGVIN_PHONE_APP_LOCKED 1u /* it cannot be opened now, and its name says so */
#define PENGVIN_PHONE_APP_MARK 2u /* the mark of something new */
/* It draws and reads its input itself. The home screen stays as it is until close, or until the
   player's input reaches the home again. */
#define PENGVIN_PHONE_APP_OVERLAY 4u

/* An app: a tile on the home screen, which the player can put in folders. Choosing it gives it the
   phone's screen and the player's presses until Back. Every callback is optional, comes on the
   title's script thread and must return at once. It can call natives, as whichever script runs then:
   what has to belong to one script is for the mod's tick. */
typedef struct pengvin_phone_app {
    uint32_t size; /* sizeof(pengvin_phone_app_t) */
    uint32_t flags; /* PENGVIN_PHONE_APP_* */
    /* The app's own among this mod's, the same from run to run: its place is kept by it. 1 to 64
       bytes. */
    pengvin_utf8_t key;
    pengvin_utf8_t name; /* 1 to 128 bytes */
    const uint8_t *icon; /* icon_width * icon_height RGBA pixels, or NULL */
    uint32_t icon_width;
    uint32_t icon_height;
    /* The key of a picture in the title's store for the tile to show, which stays empty when there
       is none of that key; 0 for icon, or a stock one without it. With both, icon is for where
       PengVIn draws it, such as in a folder: a picture a mod made shows there only so. */
    uint64_t title_icon;
    uint32_t title_app; /* the id of the title's app the tile opens, or 0 */
    uint32_t reserved; /* 0 */
    /* The player chose the tile, before anything comes of it; also while it is locked. */
    void (*on_chosen)(uintptr_t user);
    /* It has the phone's screen, which is dark until it paints. */
    void (*on_opened)(uintptr_t user);
    /* One PENGVIN_PHONE_UP.._SECOND; again when a held arrow repeats. A Back it returns false for
       closes it. */
    bool (*on_press)(uintptr_t user, uint32_t press, bool again);
    /* The mouse wheel turned, up is positive. */
    void (*on_wheel)(uintptr_t user, int32_t notches);
    void (*on_closed)(uintptr_t user, uint32_t why); /* PENGVIN_PHONE_CLOSED_* */
    uintptr_t user;
} pengvin_phone_app_t;

#define PENGVIN_PHONE_STATE_HOME 1u /* the home screen is up, maybe under an app */
#define PENGVIN_PHONE_STATE_FREE 2u /* the home screen takes the player's input */

typedef struct pengvin_phone_state {
    uint32_t size; /* set by the caller: sizeof(pengvin_phone_state_t) */
    uint32_t flags; /* PENGVIN_PHONE_STATE_* */
    uint32_t selected; /* the id of the tile that has the focus, or 0 */
    int32_t slot; /* its place on the grid from 0, or -1 */
    uint32_t open; /* the id of the app a mod added that is open, or of PengVIn's own window; or 0 */
    uint32_t reserved;
} pengvin_phone_state_t;

#define PENGVIN_PHONE_TILE_MOD 1u /* a mod or PengVIn added it */
#define PENGVIN_PHONE_TILE_FOLDER 2u
#define PENGVIN_PHONE_TILE_LOCKED 4u /* it cannot be opened now */
#define PENGVIN_PHONE_TILE_MARK 8u
#define PENGVIN_PHONE_TILE_SHOWN 16u /* it is on one of the rows that show */

typedef struct pengvin_phone_tile {
    uint32_t id;
    uint32_t flags; /* PENGVIN_PHONE_TILE_* */
    uint32_t label; /* the hash of its name among the title's texts, or 0 */
    uint32_t folder; /* the id of the folder it is in, or 0 on the home */
    uint64_t icon; /* the key of its picture in the title's store, or 0 */
    char name[96]; /* UTF-8 ending in a NUL, cut short when longer */
} pengvin_phone_tile_t;

/* Any thread. */
typedef struct pengvin_phone_api {
    uintptr_t ctx;
    /* Makes the phone ready for apps added while the title runs. Only during pengvin_mod_entry, and
       only needed when the mod adds none then. false when the phone takes no apps in this title. */
    bool (*prepare)(uintptr_t ctx);
    /* Adds an app, or changes this mod's app of the same key. Everything is copied. Its id, never
       another app's in this run; or 0 if refused: a bad size, flag, key, name or icon, something
       reserved, 64 apps already, 128 icons or 65536 names in this run from every mod together, or a
       phone not made ready while the mod loaded. A call under way on the script thread as an app
       changes can still end with what it was. */
    uint32_t (*add)(uintptr_t ctx, const pengvin_phone_app_t *app);
    /* Takes one of this mod's apps off the phone. Returns once none of its callbacks runs, or at
       once from inside one; none starts from then on. Not under a lock its callbacks wait for. All
       go when the mod shuts down. */
    bool (*remove)(uintptr_t ctx, uint32_t id);
    /* Sets PENGVIN_PHONE_APP_LOCKED and _MARK of one of this mod's apps. False for a flag that is
       none. */
    bool (*mark)(uintptr_t ctx, uint32_t id, uint32_t flags);
    /* Shows 512 x 1024 RGBA pixels, rows packed, while this mod's app id has the screen. Copied.
       false when it has not, or len is another. */
    bool (*paint)(uintptr_t ctx, uint32_t id, const uint8_t *rgba, size_t len);
    /* Opens this mod's app id as if the player chose it, at the home's next frame. false unless the
       home takes input, or for one that is locked or opens the title's. */
    bool (*open)(uintptr_t ctx, uint32_t id);
    /* Closes this mod's app id, or says that its overlay is done. false when it is not open. */
    bool (*close)(uintptr_t ctx, uint32_t id);
    /* false when out is NULL or its size is below 24. */
    bool (*state)(uintptr_t ctx, pengvin_phone_state_t *out);
    /* Writes at most cap tiles, stride bytes apart: the home's in order, then those in each folder.
       How many there are; 0 while the home is away or for a stride below 120. */
    uint32_t (*tiles)(uintptr_t ctx, pengvin_phone_tile_t *out, uint32_t stride, uint32_t cap);
} pengvin_phone_api_t;

/* --- ABI v1.8: a mod's files shown in the title's folder --- */

/* Any thread. Nothing is written to the title's folder. */
typedef struct pengvin_files_api {
    uintptr_t ctx;
    /* Shows source, a file or a folder with all that is in it now, at path in the title's folder.
       The title opens, stats and lists the mod's files there in place of its own files of those
       names in any case, and beside the others; its folders and the mod's join. It cannot change,
       move or delete them, or make files in a folder only a mod has: ERROR_ACCESS_DENIED. Files the
       title opened before this stay as they are, so replace what it opens at its start during
       pengvin_mod_entry. The title's executable, its DLLs, and shader warm-up read the real folder
       directly without this. session.to_host_path returns the overlaid file, and file watchers /
       VFS overrides continue to match the title's path.
       path has names with '/' or '\\' between them, as "common.rpf" or "pack/mine"; empty, for a
       folder, is the title's folder itself. source is inside the mod's folder or its data folder:
       absolute, or relative to the mod's folder. What is in it is listed once, by this call, and is
       to stay where it is while shown: a file added later is not shown, and one deleted later is
       neither listed nor found, nor is the title's own file it stands for. To show what is in it
       now, remove the overlay and add it again.
       A handle for remove, or 0 if refused, with the reason in PengVIn's log: a path that is
       absolute or has "..", a source elsewhere, one that is a link or goes through one in those
       folders, a link or a special file in it, more than 65535 files and folders, a file for a
       folder of the title's or a folder for a file, or a file that is shown there already. The
       first mod to show a file keeps it, and mods start in the same order every time; one file
       refused refuses all of source. */
    uint64_t (*overlay)(uintptr_t ctx, pengvin_utf8_t path, pengvin_utf8_t source);
    /* Takes one of this mod's overlays away; files the title has open stay open. All go when the
       mod shuts down, after its shutdown callback. */
    bool (*remove)(uintptr_t ctx, uint64_t handle);
} pengvin_files_api_t;

/* --- Root HostApi & ModCallbacks --- */

typedef struct pengvin_host_api {
    uint32_t abi_version;
    uint32_t size;
    uintptr_t title_base;
    uint32_t title_image_size;
    uint32_t title_timestamp;
    pengvin_utf8_t mod_id;
    pengvin_utf8_t data_dir;
    uintptr_t ctx;
    void (*log)(uintptr_t ctx, pengvin_log_level_t level, pengvin_utf8_t msg);
    void (*toast)(uintptr_t ctx, pengvin_utf8_t msg, uint32_t duration_ms);
    pengvin_actions_api_t actions;
    pengvin_config_api_t config;
    pengvin_natives_api_t natives;
    pengvin_memory_api_t memory;
    pengvin_hooks_api_t hooks;
    pengvin_input_api_t input;
    pengvin_audio_api_t audio;
    pengvin_events_api_t events;
    pengvin_world_api_t world;
    pengvin_utf8_t mod_dir;
    pengvin_actions_ext_api_t actions_ext;
    pengvin_memory_ext_api_t memory_ext;
    pengvin_gpu_ext_api_t gpu_ext;
    /* ABI v1.2 */
    pengvin_fibers_api_t fibers;
    pengvin_draw2d_api_t draw2d;
    pengvin_input_ext_api_t input_ext;
    pengvin_natives_ext_api_t natives_ext;
    /* ABI v1.3 */
    pengvin_texture_layers_api_t texture_layers;
    /* ABI v1.4 */
    pengvin_screens_api_t screens;
    pengvin_programs_api_t programs;
    /* ABI v1.5. During entry only. Copies metadata and stages mod.<mod-id>.<name>. */
    bool (*register_command)(uintptr_t ctx, const pengvin_command_desc_t *desc);
    /* ABI v1.6. The folder holding the title's executable (the title's G: drive), absolute;
       empty when the host has none or it is not UTF-8. */
    pengvin_utf8_t title_dir;
    pengvin_session_api_t session;
    pengvin_regions_api_t regions;
    pengvin_detours_api_t detours;
    pengvin_code_api_t code;
    pengvin_input_more_api_t input_more;
    pengvin_pause_menu_api_t pause_menu;
    pengvin_native_watch_api_t native_watch;
    pengvin_keyboard_api_t keyboard;
    pengvin_host_net_api_t net;
    pengvin_saves_api_t saves;
    pengvin_detours_more_api_t detours_more;
    pengvin_window_api_t window;
    pengvin_http_api_t http;
    /* ABI v1.7 */
    pengvin_phone_api_t phone;
    /* ABI v1.8 */
    pengvin_files_api_t files;
} pengvin_host_api_t;

typedef struct pengvin_mod_callbacks {
    uint32_t size;
    uintptr_t user;
    void (*tick)(uintptr_t user, uint32_t frame, double dt, bool player_ready);
    void (*overlay)(uintptr_t user, const pengvin_overlay_t *surface);
    bool (*on_key)(uintptr_t user, uint8_t vk, bool down, uint16_t repeats, uint8_t modifiers);
    bool (*on_mouse)(uintptr_t user, uint8_t buttons, int32_t dx, int32_t dy, int32_t wheel);
    uint32_t (*on_gamepad)(uintptr_t user, uint32_t slot, bool connected, pengvin_pad_t *pad);
    void (*shutdown)(uintptr_t user);
} pengvin_mod_callbacks_t;

typedef bool (*pengvin_mod_entry_fn)(
    const pengvin_host_api_t *host,
    pengvin_mod_callbacks_t *callbacks);

#if defined(__cplusplus)
#define PENGVIN_STATIC_ASSERT(cond, msg) static_assert((cond), msg)
#elif defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
#define PENGVIN_STATIC_ASSERT(cond, msg) _Static_assert((cond), msg)
#else
#define PENGVIN_STATIC_ASSERT(cond, msg)
#endif

#if defined(__x86_64__) || defined(__LP64__)
PENGVIN_STATIC_ASSERT(sizeof(pengvin_utf8_t) == 16, "pengvin_utf8_t size mismatch");
PENGVIN_STATIC_ASSERT(sizeof(pengvin_key_chord_t) == 2, "pengvin_key_chord_t size mismatch");
PENGVIN_STATIC_ASSERT(sizeof(pengvin_pad_chord_t) == 4, "pengvin_pad_chord_t size mismatch");
PENGVIN_STATIC_ASSERT(sizeof(pengvin_action_desc_t) == 80, "pengvin_action_desc_t size mismatch");
PENGVIN_STATIC_ASSERT(sizeof(pengvin_pad_t) == 28, "pengvin_pad_t size mismatch");
PENGVIN_STATIC_ASSERT(sizeof(pengvin_regs_t) == 0x190, "pengvin_regs_t size mismatch");
PENGVIN_STATIC_ASSERT(sizeof(pengvin_mesh_vertex_t) == 32, "pengvin_mesh_vertex_t size mismatch");
PENGVIN_STATIC_ASSERT(sizeof(pengvin_overlay_t) == 208, "pengvin_overlay_t size mismatch");
PENGVIN_STATIC_ASSERT(sizeof(pengvin_file_watcher_t) == 48, "pengvin_file_watcher_t size mismatch");
PENGVIN_STATIC_ASSERT(sizeof(pengvin_read_info_t) == 64, "pengvin_read_info_t size mismatch");
PENGVIN_STATIC_ASSERT(sizeof(pengvin_read_plan_t) == 24, "pengvin_read_plan_t size mismatch");
PENGVIN_STATIC_ASSERT(sizeof(pengvin_pre_upscale_frame_t) == 80, "pengvin_pre_upscale_frame_t size mismatch");
PENGVIN_STATIC_ASSERT(sizeof(pengvin_actions_ext_api_t) == 32, "pengvin_actions_ext_api_t size mismatch");
PENGVIN_STATIC_ASSERT(sizeof(pengvin_memory_ext_api_t) == 56, "pengvin_memory_ext_api_t size mismatch");
PENGVIN_STATIC_ASSERT(sizeof(pengvin_external_overlay_frame_t) == 48, "pengvin_external_overlay_frame_t size mismatch");
PENGVIN_STATIC_ASSERT(sizeof(pengvin_gpu_ext_api_t) == 128, "pengvin_gpu_ext_api_t size mismatch");
PENGVIN_STATIC_ASSERT(sizeof(pengvin_mod_callbacks_t) == 64, "pengvin_mod_callbacks_t size mismatch");
PENGVIN_STATIC_ASSERT(sizeof(pengvin_fibers_api_t) == 32, "pengvin_fibers_api_t size mismatch");
PENGVIN_STATIC_ASSERT(sizeof(pengvin_draw2d_api_t) == 80, "pengvin_draw2d_api_t size mismatch");
PENGVIN_STATIC_ASSERT(sizeof(pengvin_input_ext_api_t) == 56, "pengvin_input_ext_api_t size mismatch");
PENGVIN_STATIC_ASSERT(sizeof(pengvin_natives_ext_api_t) == 32, "pengvin_natives_ext_api_t size mismatch");
PENGVIN_STATIC_ASSERT(sizeof(pengvin_screen_watcher_t) == 40, "pengvin_screen_watcher_t size mismatch");
PENGVIN_STATIC_ASSERT(sizeof(pengvin_screen_paint_t) == 64, "pengvin_screen_paint_t size mismatch");
PENGVIN_STATIC_ASSERT(sizeof(pengvin_screen_point_t) == 12, "pengvin_screen_point_t size mismatch");
PENGVIN_STATIC_ASSERT(sizeof(pengvin_screens_api_t) == 32, "pengvin_screens_api_t size mismatch");
PENGVIN_STATIC_ASSERT(sizeof(pengvin_program_run_t) == 32, "pengvin_program_run_t size mismatch");
PENGVIN_STATIC_ASSERT(sizeof(pengvin_program_started_t) == 48, "pengvin_program_started_t size mismatch");
PENGVIN_STATIC_ASSERT(sizeof(pengvin_programs_api_t) == 16, "pengvin_programs_api_t size mismatch");
PENGVIN_STATIC_ASSERT(sizeof(pengvin_command_desc_t) == 80, "pengvin_command_desc_t size mismatch");
PENGVIN_STATIC_ASSERT(sizeof(pengvin_session_api_t) == 40, "pengvin_session_api_t size mismatch");
PENGVIN_STATIC_ASSERT(sizeof(pengvin_memory_region_t) == 48, "pengvin_memory_region_t size mismatch");
PENGVIN_STATIC_ASSERT(sizeof(pengvin_regions_api_t) == 16, "pengvin_regions_api_t size mismatch");
PENGVIN_STATIC_ASSERT(sizeof(pengvin_detour_desc_t) == 48, "pengvin_detour_desc_t size mismatch");
PENGVIN_STATIC_ASSERT(sizeof(pengvin_detours_api_t) == 40, "pengvin_detours_api_t size mismatch");
PENGVIN_STATIC_ASSERT(sizeof(pengvin_code_patch_t) == 40, "pengvin_code_patch_t size mismatch");
PENGVIN_STATIC_ASSERT(sizeof(pengvin_code_api_t) == 56, "pengvin_code_api_t size mismatch");
PENGVIN_STATIC_ASSERT(sizeof(pengvin_pointer_view_t) == 32, "pengvin_pointer_view_t size mismatch");
PENGVIN_STATIC_ASSERT(sizeof(pengvin_input_more_api_t) == 40, "pengvin_input_more_api_t size mismatch");
PENGVIN_STATIC_ASSERT(sizeof(pengvin_pause_menu_api_t) == 24, "pengvin_pause_menu_api_t size mismatch");
PENGVIN_STATIC_ASSERT(sizeof(pengvin_native_watch_desc_t) == 40, "pengvin_native_watch_desc_t size mismatch");
PENGVIN_STATIC_ASSERT(sizeof(pengvin_native_watch_api_t) == 24, "pengvin_native_watch_api_t size mismatch");
PENGVIN_STATIC_ASSERT(sizeof(pengvin_keyboard_api_t) == 32, "pengvin_keyboard_api_t size mismatch");
PENGVIN_STATIC_ASSERT(sizeof(pengvin_host_net_api_t) == 16, "pengvin_host_net_api_t size mismatch");
PENGVIN_STATIC_ASSERT(sizeof(pengvin_save_blobs_t) == 40, "pengvin_save_blobs_t size mismatch");
PENGVIN_STATIC_ASSERT(sizeof(pengvin_save_watcher_t) == 40, "pengvin_save_watcher_t size mismatch");
PENGVIN_STATIC_ASSERT(sizeof(pengvin_saves_api_t) == 32, "pengvin_saves_api_t size mismatch");
PENGVIN_STATIC_ASSERT(sizeof(pengvin_detours_more_api_t) == 16, "pengvin_detours_more_api_t size mismatch");
PENGVIN_STATIC_ASSERT(sizeof(pengvin_window_point_t) == 8, "pengvin_window_point_t size mismatch");
PENGVIN_STATIC_ASSERT(sizeof(pengvin_window_api_t) == 24, "pengvin_window_api_t size mismatch");
PENGVIN_STATIC_ASSERT(sizeof(pengvin_http_answer_t) == 32, "pengvin_http_answer_t size mismatch");
PENGVIN_STATIC_ASSERT(sizeof(pengvin_http_get_t) == 72, "pengvin_http_get_t size mismatch");
PENGVIN_STATIC_ASSERT(sizeof(pengvin_http_api_t) == 24, "pengvin_http_api_t size mismatch");
PENGVIN_STATIC_ASSERT(sizeof(pengvin_phone_app_t) == 120, "pengvin_phone_app_t size mismatch");
PENGVIN_STATIC_ASSERT(sizeof(pengvin_phone_state_t) == 24, "pengvin_phone_state_t size mismatch");
PENGVIN_STATIC_ASSERT(sizeof(pengvin_phone_tile_t) == 120, "pengvin_phone_tile_t size mismatch");
PENGVIN_STATIC_ASSERT(sizeof(pengvin_phone_api_t) == 80, "pengvin_phone_api_t size mismatch");
PENGVIN_STATIC_ASSERT(sizeof(pengvin_files_api_t) == 24, "pengvin_files_api_t size mismatch");
PENGVIN_STATIC_ASSERT(sizeof(pengvin_host_api_t) == 1728, "pengvin_host_api_t size mismatch");
#endif

#ifdef __cplusplus
}
#endif

#endif /* PENGVIN_MOD_H */
