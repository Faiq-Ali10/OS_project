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


#define ICU_CAPACITY      4
#define ISO_CAPACITY      4
#define GEN_CAPACITY      12
#define MAX_BEDS          (ICU_CAPACITY + ISO_CAPACITY + GEN_CAPACITY)

#define ICU_CARE_UNITS    3
#define ISO_CARE_UNITS    2
#define GEN_CARE_UNITS    1


#define TOTAL_CARE_UNITS  (ICU_CAPACITY * ICU_CARE_UNITS + \
                           ISO_CAPACITY * ISO_CARE_UNITS + \
                           GEN_CAPACITY * GEN_CARE_UNITS)


#define PAGE_SIZE         2
#define TOTAL_PAGES       (TOTAL_CARE_UNITS / PAGE_SIZE)


#define MAX_PATIENTS      100
#define MAX_PARTITIONS    64
#define MAX_QUEUE         50
#define NAME_LEN          64


#define BED_ICU           0
#define BED_ISO           1
#define BED_GEN           2


#define STRATEGY_BEST     0
#define STRATEGY_FIRST    1
#define STRATEGY_WORST    2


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




typedef struct {
    int    patient_id;
    char   name[NAME_LEN];
    int    age;
    int    severity;
    int    priority;
    int    care_units;
    time_t arrival_time;
    int    treatment_time;
    int    bed_type;
} PatientRecord;


typedef struct {
    int  partition_id;
    int  start_unit;
    int  size;
    int  is_free;
    int  patient_id;
    char bed_type[16];
} BedPartition;


typedef struct {
    BedPartition partitions[MAX_PARTITIONS];
    int          partition_count;
    int          ward[TOTAL_CARE_UNITS];
    int          page_table[TOTAL_PAGES];
    int          total_patients_served;
    int          active_icu;
    int          active_iso;
} WardSharedMemory;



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
        case BED_ICU: return (rand() % 11) + 5;
        case BED_GEN: return (rand() % 7)  + 2;
        case BED_ISO: return (rand() % 8)  + 3;
        default:      return 5;
    }
}

#endif
