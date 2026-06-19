#include <stdio.h>
#include <pthread.h>
#include <stdatomic.h>
#include <unistd.h>
#include <stdlib.h>
#include <stdbool.h>

#define NUM_CPUS 4
#define SPINUNIT 100 // nanoseconds, simulated by usleep(0) or just spinning

atomic_int late_cpus_in = 0;
atomic_int late_cpus_out = 0;
pthread_mutex_t update_lock = PTHREAD_MUTEX_INITIALIZER;
bool microcode_check_called = false;

typedef enum {
    UCODE_OK = 0,
    UCODE_NEW,
    UCODE_UPDATED,
    UCODE_NFOUND,
    UCODE_ERROR,
} ucode_state;

int __wait_for_cpus(atomic_int *t, int all_cpus) {
    atomic_fetch_add(t, 1);
    while (atomic_load(t) < all_cpus) {
        // In real kernel, this has a timeout and touch_nmi_watchdog()
        // For simulation, we just spin.
    }
    return 0;
}

void microcode_check() {
    microcode_check_called = true;
    printf("System: microcode_check() called.\n");
}

void* cpu_thread(void* arg) {
    int id = *(int*)arg;
    ucode_state err = UCODE_OK;
    int ret = 0;

    // Simulate __reload_late logic
    if (__wait_for_cpus(&late_cpus_in, NUM_CPUS)) return (void*)-1;

    pthread_mutex_lock(&update_lock);
    // Simulate apply_microcode_local
    if (id == 2) {
        printf("CPU %d: Update FAILED!\n", id);
        err = UCODE_ERROR;
    } else {
        printf("CPU %d: Update SUCCESS.\n", id);
        err = UCODE_UPDATED;
    }
    pthread_mutex_unlock(&update_lock);

    if (err > UCODE_NFOUND) {
        ret = -1;
    } else if (err == UCODE_UPDATED || err == UCODE_OK) {
        ret = 1;
    }

    if (__wait_for_cpus(&late_cpus_out, NUM_CPUS)) {
        printf("CPU %d: PANIC! Timeout during update.\n", id);
        exit(1);
    }

    return (void*)(long)ret;
}

int main() {
    pthread_t threads[NUM_CPUS];
    int ids[NUM_CPUS];
    int results[NUM_CPUS];
    int final_ret = 0;

    printf("Starting microcode reload simulation...\n");

    for (int i = 0; i < NUM_CPUS; i++) {
        ids[i] = i;
        pthread_create(&threads[i], NULL, cpu_thread, &ids[i]);
    }

    for (int i = 0; i < NUM_CPUS; i++) {
        void* res;
        pthread_join(threads[i], &res);
        results[i] = (int)(long)res;
        // stop_machine returns the first error or the last result
        if (final_ret == 0 || (int)(long)res < 0) {
            final_ret = (int)(long)res;
        }
    }

    printf("Simulation finished. stop_machine returned: %d\n", final_ret);

    if (final_ret > 0) {
        microcode_check();
    } else {
        printf("System: microcode_check() SKIPPED because of error.\n");
    }

    // Check for mixed state
    bool mixed = false;
    for (int i = 1; i < NUM_CPUS; i++) {
        if (results[i] != results[0]) mixed = true;
    }
    if (mixed) {
        printf("RESULT: Mixed microcode state detected! (Some CPUs updated, some failed)\n");
    } else {
        printf("RESULT: Consistent state.\n");
    }

    return 0;
}
