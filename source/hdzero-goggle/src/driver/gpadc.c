#include <pthread.h>
#include "gpadc.h"

#if defined(HDZBOXPRO) || defined(HDZGOGGLE2)

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#include <log/log.h>

#include "../core/common.hh"
#include "util/system.h"

void gpadc_init() {
    char buf[128];

    // open gpadc clock
    sprintf(buf, "aww 0x030019ec 0x00010001");
    system_exec(buf);

    // open adc channel 0
    sprintf(buf, "aww 0x05070008 0x00000001");
    system_exec(buf);
}

void gpadc_on(uint8_t is_on) {
    char buf[128];

    if (is_on) {
        sprintf(buf, "aww 0x05070004 0xffbd0000");
    } else {
        sprintf(buf, "aww 0x05070004 0xffbc0000");
    }

    system_exec(buf);
}

int gpdac0_get() {
    char buf[128];

#ifdef EMULATOR_BUILD
    return -1;
#endif

    static pthread_mutex_t adc_mutex = PTHREAD_MUTEX_INITIALIZER;
    pthread_mutex_lock(&adc_mutex);

    sprintf(buf, "awr 0x05070080 > %s", ADC0_FILE);
    system(buf);

    FILE *file = fopen(ADC0_FILE, "r");
    if (file == NULL) {
        LOGI("%s open failed", ADC0_FILE);
        pthread_mutex_unlock(&adc_mutex);
        return -1;
    }

    char line[128];
    int reg = -1;
    if (fgets(line, sizeof(line), file) != NULL) {
        char *colon = strchr(line, ':');
        if (colon != NULL) {
            reg = (int)strtoul(colon + 1, NULL, 0);
        } else {
            char *p = strstr(line, "0x");
            if (p) {
                p = strstr(p + 2, "0x");
                if (p) {
                    reg = (int)strtoul(p, NULL, 0);
                }
            }
        }
    }
    fclose(file);
    pthread_mutex_unlock(&adc_mutex);
    if (reg >= 0) {
        reg &= 0x0FFF;
    }
    return reg;
}
#else
void gpadc_init() {}
void gpadc_on(uint8_t is_on) {}
int gpdac0_get() {}
#endif
