/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef __ASM_J716F_EARLY_DISPLAY_H
#define __ASM_J716F_EARLY_DISPLAY_H

#include <linux/init.h>

void __init j716f_early_display_mark(const char *text);
void __init j716f_early_display_panic_register(void);
void __init j716f_early_display_panic_unregister(void);
void __init j716f_early_console_register(void);
void __init j716f_early_console_unregister(void);

#endif /* __ASM_J716F_EARLY_DISPLAY_H */
