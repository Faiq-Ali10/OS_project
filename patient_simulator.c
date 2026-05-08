/*
 * ============================================================
 * Project : Hospital Patient Triage & Bed Allocator
 * File    : patient_simulator.c
 * Members : Muhammad Abdullah (24F-0613) , Faiq Ali (24F-0533)
 * Purpose : Simulates patient treatment; attaches to shared
 *           memory, sleeps for treatment, notifies discharge
 * Compile : gcc -Wall -Wextra -o patient_simulator patient_simulator.c -lrt
 * ============================================================
 */
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <string.h>
#include <time.h>
#include <sys/mman.h>
#include "hospital.h"

int main(int argc, char *argv[])
{
    if (argc != 6) {
        fprintf(stderr, "Usage: patient_simulator <id> <priority> <bed_part> <bed_type> <care_units>\n");
        return 1;
    }

    int patient_id = atoi(argv[1]);
    int priority   = atoi(argv[2]);
    int bed_part   = atoi(argv[3]);
    int bed_type   = atoi(argv[4]);
    int care_units = atoi(argv[5]);

    srand(time(NULL) + patient_id);
    int sleep_time = get_treatment_time(bed_type);

    /* Attach to shared memory (read-only) */
    int shm_fd = shm_open(SHM_NAME, O_RDONLY, 0666);
    WardSharedMemory *ward = NULL;
    if (shm_fd >= 0) {
        ward = mmap(NULL, sizeof(WardSharedMemory), PROT_READ, MAP_SHARED, shm_fd, 0);
        if (ward == MAP_FAILED) ward = NULL;
    }

    printf("\n[Patient %d] ARRIVED | Name priority=%d | Type=%s | CareUnits=%d | Partition=%d\n",
           patient_id, priority, bed_type_str(bed_type), care_units, bed_part);
    printf("[Patient %d] Treatment STARTED | Est. time: %ds\n", patient_id, sleep_time);

    /* Show ward snapshot from shared memory */
    if (ward) {
        printf("[Patient %d] Ward snapshot — %d partitions, served=%d\n",
               patient_id, ward->partition_count, ward->total_patients_served);
    }
    fflush(stdout);

    /* Simulate treatment */
    sleep(sleep_time);

    printf("[Patient %d] DISCHARGED after %ds treatment\n", patient_id, sleep_time);
    fflush(stdout);

    /* Notify admissions via named FIFO */
    int fd = open(FIFO_DISCHARGE, O_WRONLY);
    if (fd >= 0) {
        char msg[32];
        int len = snprintf(msg, sizeof(msg), "%d", patient_id);
        write(fd, msg, len + 1);
        close(fd);
    } else {
        perror("patient_simulator: could not open discharge FIFO");
    }

    /* Detach shared memory */
    if (ward)   munmap((void*)ward, sizeof(WardSharedMemory));
    if (shm_fd >= 0) close(shm_fd);

    return 0;
}
