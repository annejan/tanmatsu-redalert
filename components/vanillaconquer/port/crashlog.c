// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// See crashlog.h. esp_panic_handler is wrapped (-Wl,--wrap=esp_panic_handler,
// as the ESP-IDF documentation describes): record, then hand over.

#include "crashlog.h"

#include <stdint.h>
#include <string.h>

#include "esp_attr.h"
#include "esp_log.h"
#include "esp_memory_utils.h"
#include "esp_private/panic_internal.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "riscv/rvruntime-frames.h"

#define CRASH_MAGIC       0x52414b43  // "RAKC"
#define CRASH_STACK_WORDS 48

typedef struct {
    uint32_t magic;
    int      core;
    uint32_t mepc, ra, sp, mcause, mtval;
    char     reason[48];
    char     task[16];
    uint32_t stack[CRASH_STACK_WORDS];
} crash_record_t;

static RTC_NOINIT_ATTR crash_record_t record;
static const char                     TAG[] = "crashlog";

void __real_esp_panic_handler(panic_info_t* info);

void __wrap_esp_panic_handler(panic_info_t* info) {
    memset(&record, 0, sizeof(record));
    record.core = info->core;
    if (info->reason != NULL) {
        strlcpy(record.reason, info->reason, sizeof(record.reason));
    }
    const RvExcFrame* frame = (const RvExcFrame*)info->frame;
    if (frame != NULL) {
        record.mepc   = frame->mepc;
        record.ra     = frame->ra;
        record.sp     = frame->sp;
        record.mcause = frame->mcause;
        record.mtval  = frame->mtval;
        const uint32_t* stack = (const uint32_t*)frame->sp;
        for (int i = 0; i < CRASH_STACK_WORDS; i++) {
            if (!esp_ptr_byte_accessible(stack + i)) {
                break;
            }
            record.stack[i] = stack[i];
        }
    }
    TaskHandle_t task = xTaskGetCurrentTaskHandleForCore(info->core);
    if (task != NULL) {
        strlcpy(record.task, pcTaskGetName(task), sizeof(record.task));
    }
    record.magic = CRASH_MAGIC;

    __real_esp_panic_handler(info);
}

void crashlog_report(void) {
    if (record.magic != CRASH_MAGIC) {
        return;
    }
    record.magic = 0;

    ESP_LOGW(TAG, "The previous run crashed: '%s' on core %d in task '%.16s'", record.reason, record.core,
             record.task);
    ESP_LOGW(TAG, "MEPC 0x%08lx RA 0x%08lx SP 0x%08lx MCAUSE 0x%08lx MTVAL 0x%08lx", (unsigned long)record.mepc,
             (unsigned long)record.ra, (unsigned long)record.sp, (unsigned long)record.mcause,
             (unsigned long)record.mtval);
    // Words on the stack that point into code are likely return addresses:
    // the closest thing to a backtrace without frame pointers.
    char line[160];
    int  len = 0;
    for (int i = 0; i < CRASH_STACK_WORDS; i++) {
        uint32_t word = record.stack[i];
        if (esp_ptr_executable((void*)word)) {
            len += snprintf(line + len, sizeof(line) - len, " 0x%08lx", (unsigned long)word);
            if (len > (int)sizeof(line) - 12) {
                ESP_LOGW(TAG, "Code addresses on the stack:%s", line);
                len = 0;
            }
        }
    }
    if (len > 0) {
        ESP_LOGW(TAG, "Code addresses on the stack:%s", line);
    }
}
