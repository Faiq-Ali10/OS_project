/*
 * ============================================================
 * Project : Hospital Patient Triage & Bed Allocator
 * File    : hospital.h
 * Group   : My Group
 * Members : Muhammad Abdullah (24F-0613) , Faiq Ali (24F-0533)
 * Date    : 2026-02-07
 * Purpose : Shared header — constants, data structures, IPC keys
 * ============================================================
 */

#ifndef HOSPITAL_H
#define HOSPITAL_H

#include <time.h>
#include <semaphore.h>
#include <pthread.h>

/* ==================== Ward Configuration ==================== */
#define ICU_CAPACITY      4
#define ISO_CAPACITY      4
#define GEN_CAPACITY      12
#define MAX_BEDS          (ICU_CAPACITY + ISO_CAPACITY + GEN_CAPACITY)

#define ICU_CARE_UNITS    3
#define ISO_CARE_UNITS    2
#define GEN_CARE_UNITS    1

/* Total care units = 4*3 + 4*2 + 12*1 = 32 */
#define TOTAL_CARE_UNITS  (ICU_CAPACITY * ICU_CARE_UNITS + \
                           ISO_CAPACITY * ISO_CARE_UNITS + \
                           GEN_CAPACITY * GEN_CARE_UNITS)

/* ==================== Paging ================================ */
#define PAGE_SIZE         2
#define TOTAL_PAGES       (TOTAL_CARE_UNITS / PAGE_SIZE)

/* ==================== Limits ================================ */
#define MAX_PATIENTS      100
#define MAX_PARTITIONS    64
#define MAX_QUEUE         50
#define NAME_LEN          64

/* ==================== Bed Type Codes ======================== */
#define BED_ICU           0
#define BED_ISO           1
#define BED_GEN           2

/* ==================== Allocation Strategy =================== */
#define STRATEGY_BEST     0
#define STRATEGY_FIRST    1
#define STRATEGY_WORST    2

/* ==================== IPC Names ============================= */
#define SHM_NAME          "/ward_shm"
#define SHM_KEY           0xBEDF00D

#define SEM_ICU_NAME      "/sem_icu_limit"
#define SEM_ISO_NAME      "/sem_iso_limit"
#define SEM_QUEUE_ITEMS   "/sem_queue_items"
#define SEM_QUEUE_SLOTS   "/sem_queue_slots"

#define FIFO_DISCHARGE    "/tmp/discharge_fifo"
#define FIFO_INTAKE       "/tmp/patient_intake_fifo"

#define MMAP_RECORDS_FILE "patient_records.dat"
#define MMAP_RECORDS_SIZE (MAX_PATIENTS * 256)

/* ==================== Data Structures ======================= */

/* Patient record passed via IPC */
typedef struct {
    int    patient_id;
    char   name[NAME_LEN];
    int    age;
    int    severity;       /* 1-10 raw severity from triage */
    int    priority;       /* 1-5 computed triage priority   */
    int    care_units;     /* memory units required          */
    time_t arrival_time;
    int    treatment_time; /* estimated treatment in seconds */
    int    bed_type;       /* BED_ICU, BED_ISO, BED_GEN     */
} PatientRecord;

/* Single bed partition in the ward memory model */
typedef struct {
    int  partition_id;
    int  start_unit;       /* index in ward array            */
    int  size;             /* number of care units           */
    int  is_free;          /* 1 = FREE, 0 = OCCUPIED        */
    int  patient_id;       /* -1 if free                    */
    char bed_type[16];     /* "ICU", "GENERAL", "ISOLATION" */
} BedPartition;

/* Shared memory layout for the ward */
typedef struct {
    BedPartition partitions[MAX_PARTITIONS];
    int          partition_count;
    int          ward[TOTAL_CARE_UNITS];     /* -1=free, else patient_id */
    int          page_table[TOTAL_PAGES];    /* -1=free, else patient_id */
    int          total_patients_served;
    int          active_icu;
    int          active_iso;
} WardSharedMemory;

/* ==================== Utility Functions ===================== */

static inline int get_care_units(int priority)
{
    if (priority <= 2) return ICU_CARE_UNITS;
    if (priority == 3) return ISO_CARE_UNITS;
    return GEN_CARE_UNITS;
}

static inline int get_bed_type(int priority)
{
    if (priority <= 2) return BED_ICU;
    if (priority == 3) return BED_ISO;
    return BED_GEN;
}

static inline const char *bed_type_str(int bed_type)
{
    switch (bed_type) {
        case BED_ICU: return "ICU";
        case BED_ISO: return "ISOLATION";
        case BED_GEN: return "GENERAL";
        default:      return "UNKNOWN";
    }
}

static inline int get_treatment_time(int bed_type)
{
    switch (bed_type) {
        case BED_ICU: return (rand() % 11) + 5;   /* 5-15s  */
        case BED_GEN: return (rand() % 7)  + 2;   /* 2-8s   */
        case BED_ISO: return (rand() % 8)  + 3;   /* 3-10s  */
        default:      return 5;
    }
}

#endif /* HOSPITAL_H */
