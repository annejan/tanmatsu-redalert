// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// See profiler.h. The first word of a task's control block points at its
// saved context (an RvExcFrame); that is up to date whenever the task is not
// running, which it is not while this task, with a higher priority on the
// same core, runs.

#include "profiler.h"

#include <stdio.h>
#include <string.h>

#include "esp_heap_caps.h"
#include "esp_memory_utils.h"
#include "soc/soc.h"
#include "freertos/semphr.h"
#include "esp_log.h"
#include "riscv/rvruntime-frames.h"

#define MAX_SAMPLES 6000  // a minute at 100 Hz

#define STACK_CODE 20  // flash code addresses taken from the stack: a rough backtrace

typedef struct {
    uint32_t pc;
    uint32_t ra;
    uint32_t state;  // eTaskState of the game task; bits 8-15: profiler_io
    uint32_t stack[STACK_CODE];
} sample_t;

volatile uint8_t profiler_io = PROFILER_IO_NONE;

static const char         TAG[]       = "profiler";
static sample_t*          samples     = NULL;
static volatile int       count       = 0;
static volatile bool      running     = false;
static TaskHandle_t       target      = NULL;
static TaskHandle_t       sampler     = NULL;
static SemaphoreHandle_t  done        = NULL;

static void sample_task(void* arg) {
    (void)arg;
    while (running) {
        vTaskDelay(1);
        if (count < MAX_SAMPLES) {
            const RvExcFrame* frame = *(const RvExcFrame* const*)target;
            samples[count].pc    = frame->mepc;
            samples[count].ra    = frame->ra;
            samples[count].state = (uint32_t)eTaskGetState(target);
            const uint32_t* words = (const uint32_t*)(frame + 1);
            int             found = 0;
            samples[count].state |= (uint32_t)profiler_io << 8;
            // Only code in flash: the game, FatFS and the C library. The
            // drivers and FreeRTOS in IRAM would fill the backtrace.
            for (int w = 0; w < 2048 && found < STACK_CODE; w++) {
                if (words[w] >= SOC_IROM_LOW && words[w] < SOC_IROM_HIGH) {
                    samples[count].stack[found++] = words[w];
                }
            }
            count++;
        }
    }
    xSemaphoreGive(done);
    vTaskDelete(NULL);
}

void profiler_start(TaskHandle_t task, int core) {
    samples = heap_caps_calloc(MAX_SAMPLES, sizeof(sample_t), MALLOC_CAP_SPIRAM);
    done    = xSemaphoreCreateBinary();
    if (samples == NULL || done == NULL) {
        return;
    }
    target  = task;
    running = true;
    xTaskCreatePinnedToCore(sample_task, "ra-profiler", 2048, NULL, 10, &sampler, core);
}

void profiler_stop(const char* path) {
    if (!running) {
        return;
    }
    running = false;
    xSemaphoreTake(done, portMAX_DELAY);

    FILE* f = fopen(path, "wb");
    if (f != NULL) {
        fwrite(samples, sizeof(sample_t), count, f);
        fclose(f);
    }
    ESP_LOGI(TAG, "%d samples (%d ms) written to %s", count, count * portTICK_PERIOD_MS, path);
    heap_caps_free(samples);
    samples = NULL;
}
