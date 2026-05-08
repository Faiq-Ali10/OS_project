/*
 * ============================================================
 * Project : Hospital Patient Triage & Bed Allocator
 * File    : bed_allocator.h
 * Group   : My Group
 * Members : Muhammad Abdullah (24F-0613) , Faiq Ali (24F-0533)
 * Date    : 2026-02-07
 * Purpose : Memory management header — allocation, coalescing,
 *           fragmentation, paging
 * ============================================================
 */

#ifndef BED_ALLOCATOR_H
#define BED_ALLOCATOR_H

#include "hospital.h"

/* Initialize the ward: single free partition of TOTAL_CARE_UNITS */
void init_ward(WardSharedMemory *ward);

/* Allocate a bed using the selected strategy.
 * Returns partition index on success, -1 if no fit found.
 * strategy: STRATEGY_BEST, STRATEGY_FIRST, STRATEGY_WORST */
int allocate_bed(WardSharedMemory *ward, int care_units,
                 int patient_id, const char *bed_type, int strategy);

/* Free a bed by patient_id. Returns 0 on success, -1 if not found. */
int free_bed(WardSharedMemory *ward, int patient_id);

/* Coalesce adjacent free partitions */
void coalesce_free(WardSharedMemory *ward);

/* Print the current ward map to stdout */
void print_ward_map(WardSharedMemory *ward, const char *label);

/* Compute and print fragmentation stats; log to memory_log.txt */
void report_fragmentation(WardSharedMemory *ward, FILE *log_file);

/* Update page table after allocation */
void update_page_table_alloc(WardSharedMemory *ward, int start, int size, int patient_id);

/* Update page table after deallocation */
void update_page_table_free(WardSharedMemory *ward, int start, int size);

/* Report internal fragmentation (paging) */
void report_paging(WardSharedMemory *ward, int care_units, int patient_id);

#endif /* BED_ALLOCATOR_H */
