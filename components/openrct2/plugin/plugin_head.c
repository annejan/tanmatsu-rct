// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The head of the plugin (rct_plugin_head.h). plugin.ld puts it first.
// The name is set by link_plugin.py, together with the app's SHA-256.

#include "rct_plugin_head.h"

extern char __plugin_area[];
extern char __plugin_file_end[];
extern char __plugin_end[];
extern char __plugin_eh_frame[];
extern const rct_plugin_func_t __plugin_ctors[];
extern const rct_plugin_func_t __plugin_ctors_end[];
extern const rct_plugin_func_t __plugin_dtors[];
extern const rct_plugin_func_t __plugin_dtors_end[];

int rct_engine_main(void);

__attribute__((section(".rct_plugin_head"), used)) const rct_plugin_head_t rct_plugin_head = {
    .magic          = RCT_PLUGIN_MAGIC,
    .head_version   = RCT_PLUGIN_HEAD_VERSION,
    .app_elf_sha256 = RCT_PLUGIN_SHA_PLACEHOLDER,
    .name           = "",
    .link_address   = (uint32_t)__plugin_area,
    .file_end       = (uint32_t)__plugin_file_end,
    .end            = (uint32_t)__plugin_end,
    .ctors          = __plugin_ctors,
    .ctors_end      = __plugin_ctors_end,
    .dtors          = __plugin_dtors,
    .dtors_end      = __plugin_dtors_end,
    .eh_frame       = __plugin_eh_frame,
    .entry          = rct_engine_main,
};
