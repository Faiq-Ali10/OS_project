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


void init_ward(WardSharedMemory *ward);


int allocate_bed(WardSharedMemory *ward, int care_units,
                 int patient_id, const char *bed_type, int strategy);


int free_bed(WardSharedMemory *ward, int patient_id);


void coalesce_free(WardSharedMemory *ward);


void print_ward_map(WardSharedMemory *ward, const char *label);


void report_fragmentation(WardSharedMemory *ward, FILE *log_file);


void update_page_table_alloc(WardSharedMemory *ward, int start, int size, int patient_id);


void update_page_table_free(WardSharedMemory *ward, int start, int size);


void report_paging(WardSharedMemory *ward, int care_units, int patient_id);

#endif
