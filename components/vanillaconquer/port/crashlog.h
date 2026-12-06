// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Crash reports without a serial console: the panic handler keeps the
// registers and the top of the stack in RTC memory, which survives the
// restart, and the next run writes them to the log on the SD card. Turn the
// addresses into source lines with:
//   riscv32-esp-elf-addr2line -pfiaC -e build/tanmatsu/application.elf <addr>...
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

/// Log the report of the previous crash, if there is one, and forget it.
void crashlog_report(void);

#ifdef __cplusplus
}
#endif
