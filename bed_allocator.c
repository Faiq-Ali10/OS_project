/*
 * ============================================================
 * Project : Hospital Patient Triage & Bed Allocator
 * File    : bed_allocator.c
 * Group   : My Group
 * Members : Muhammad Abdullah (24F-0613) , Faiq Ali (24F-0533)
 * Date    : 2026-02-07
 * Purpose : Memory management — Best/First/Worst-Fit allocation,
 *           coalescing, fragmentation reporting, paging simulation
 * ============================================================
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "bed_allocator.h"

/* ============================================================
 * init_ward — set up the ward as one big free partition
 * ============================================================ */
void init_ward(WardSharedMemory *ward)
{
    memset(ward, 0, sizeof(WardSharedMemory));

    /* Single free partition spanning the entire ward */
    ward->partitions[0].partition_id = 0;
    ward->partitions[0].start_unit   = 0;
    ward->partitions[0].size         = TOTAL_CARE_UNITS;
    ward->partitions[0].is_free      = 1;
    ward->partitions[0].patient_id   = -1;
    strcpy(ward->partitions[0].bed_type, "FREE");
    ward->partition_count = 1;

    /* Mark entire ward array as free */
    for (int i = 0; i < TOTAL_CARE_UNITS; i++)
        ward->ward[i] = -1;

    /* Mark entire page table as free */
    for (int i = 0; i < TOTAL_PAGES; i++)
        ward->page_table[i] = -1;

    ward->total_patients_served = 0;
    ward->active_icu = 0;
    ward->active_iso = 0;
}

/* ============================================================
 * allocate_bed — Best-Fit / First-Fit / Worst-Fit
 * Returns partition index, or -1 on failure
 * ============================================================ */
int allocate_bed(WardSharedMemory *ward, int care_units,
                 int patient_id, const char *bed_type, int strategy)
{
    int best_idx  = -1;
    int best_size = (strategy == STRATEGY_WORST) ? -1 : TOTAL_CARE_UNITS + 1;

    for (int i = 0; i < ward->partition_count; i++) {
        if (!ward->partitions[i].is_free)
            continue;
        if (ward->partitions[i].size < care_units)
            continue;

        int sz = ward->partitions[i].size;

        switch (strategy) {
        case STRATEGY_FIRST:
            best_idx = i;
            goto found;           /* first fit — take immediately */

        case STRATEGY_BEST:
            if (sz < best_size) {
                best_size = sz;
                best_idx  = i;
            }
            break;

        case STRATEGY_WORST:
            if (sz > best_size) {
                best_size = sz;
                best_idx  = i;
            }
            break;
        }
    }

found:
    if (best_idx < 0)
        return -1;

    BedPartition *p = &ward->partitions[best_idx];
    int leftover    = p->size - care_units;

    /* Occupy this partition */
    p->is_free    = 0;
    p->patient_id = patient_id;
    p->size       = care_units;
    strncpy(p->bed_type, bed_type, 15);
    p->bed_type[15] = '\0';

    /* Mark ward array */
    for (int u = p->start_unit; u < p->start_unit + care_units; u++)
        ward->ward[u] = patient_id;

    /* Split: create a new free partition for leftover space */
    if (leftover > 0 && ward->partition_count < MAX_PARTITIONS) {
        /* Shift partitions right to insert after best_idx */
        for (int j = ward->partition_count; j > best_idx + 1; j--)
            ward->partitions[j] = ward->partitions[j - 1];

        ward->partition_count++;

        BedPartition *nf = &ward->partitions[best_idx + 1];
        nf->partition_id = best_idx + 1;
        nf->start_unit   = p->start_unit + care_units;
        nf->size         = leftover;
        nf->is_free      = 1;
        nf->patient_id   = -1;
        strcpy(nf->bed_type, "FREE");

        /* Renumber partition IDs */
        for (int j = 0; j < ward->partition_count; j++)
            ward->partitions[j].partition_id = j;
    }

    /* Update page table */
    update_page_table_alloc(ward, p->start_unit, care_units, patient_id);

    ward->total_patients_served++;
    return best_idx;
}

/* ============================================================
 * free_bed — free a partition by patient_id
 * ============================================================ */
int free_bed(WardSharedMemory *ward, int patient_id)
{
    for (int i = 0; i < ward->partition_count; i++) {
        if (!ward->partitions[i].is_free &&
            ward->partitions[i].patient_id == patient_id)
        {
            ward->partitions[i].is_free    = 1;
            ward->partitions[i].patient_id = -1;
            strcpy(ward->partitions[i].bed_type, "FREE");

            /* Clear ward array */
            int start = ward->partitions[i].start_unit;
            int size  = ward->partitions[i].size;
            for (int u = start; u < start + size; u++)
                ward->ward[u] = -1;

            /* Update page table */
            update_page_table_free(ward, start, size);

            return 0;
        }
    }
    return -1;
}

/* ============================================================
 * coalesce_free — merge adjacent free partitions
 * ============================================================ */
void coalesce_free(WardSharedMemory *ward)
{
    int merged = 1;
    while (merged) {
        merged = 0;
        for (int i = 0; i < ward->partition_count - 1; i++) {
            if (ward->partitions[i].is_free &&
                ward->partitions[i + 1].is_free)
            {
                /* Merge partition i+1 into i */
                ward->partitions[i].size += ward->partitions[i + 1].size;

                /* Shift remaining partitions left */
                for (int j = i + 1; j < ward->partition_count - 1; j++)
                    ward->partitions[j] = ward->partitions[j + 1];

                ward->partition_count--;

                /* Renumber */
                for (int j = 0; j < ward->partition_count; j++)
                    ward->partitions[j].partition_id = j;

                merged = 1;
                break;     /* restart scan */
            }
        }
    }
}

/* ============================================================
 * print_ward_map
 * ============================================================ */
void print_ward_map(WardSharedMemory *ward, const char *label)
{
    printf("\n--- Ward Map (%s) ---\n", label);
    printf("Unit: ");
    for (int i = 0; i < TOTAL_CARE_UNITS; i++)
        printf("%3d", i);
    printf("\nData: ");
    for (int i = 0; i < TOTAL_CARE_UNITS; i++) {
        if (ward->ward[i] == -1)
            printf("  .");
        else
            printf("%3d", ward->ward[i]);
    }
    printf("\n");

    printf("Partitions (%d):\n", ward->partition_count);
    for (int i = 0; i < ward->partition_count; i++) {
        BedPartition *p = &ward->partitions[i];
        printf("  [%d] start=%2d size=%2d %s",
               p->partition_id, p->start_unit, p->size,
               p->is_free ? "FREE" : "OCCUPIED");
        if (!p->is_free)
            printf(" patient=%d type=%s", p->patient_id, p->bed_type);
        printf("\n");
    }
    printf("----------------------------\n");
    fflush(stdout);
}

/* ============================================================
 * report_fragmentation
 * ============================================================ */
void report_fragmentation(WardSharedMemory *ward, FILE *log_file)
{
    int total_free    = 0;
    int largest_block = 0;

    for (int i = 0; i < ward->partition_count; i++) {
        if (ward->partitions[i].is_free) {
            total_free += ward->partitions[i].size;
            if (ward->partitions[i].size > largest_block)
                largest_block = ward->partitions[i].size;
        }
    }

    double ext_frag = 0.0;
    if (total_free > 0)
        ext_frag = (1.0 - (double)largest_block / (double)total_free) * 100.0;

    time_t now = time(NULL);
    struct tm *t = localtime(&now);
    char ts[64];
    strftime(ts, sizeof(ts), "%Y-%m-%d %H:%M:%S", t);

    printf("[Fragmentation] Free=%d  LargestBlock=%d  ExtFrag=%.1f%%\n",
           total_free, largest_block, ext_frag);
    fflush(stdout);

    if (log_file) {
        fprintf(log_file, "[%s] Free=%d  LargestBlock=%d  ExtFrag=%.1f%%\n",
                ts, total_free, largest_block, ext_frag);
        fflush(log_file);
    }
}

/* ============================================================
 * Paging helpers
 * ============================================================ */
void update_page_table_alloc(WardSharedMemory *ward, int start, int size, int patient_id)
{
    int first_page = start / PAGE_SIZE;
    int last_unit  = start + size - 1;
    int last_page  = last_unit / PAGE_SIZE;

    for (int pg = first_page; pg <= last_page && pg < TOTAL_PAGES; pg++)
        ward->page_table[pg] = patient_id;
}

void update_page_table_free(WardSharedMemory *ward, int start, int size)
{
    int first_page = start / PAGE_SIZE;
    int last_unit  = start + size - 1;
    int last_page  = last_unit / PAGE_SIZE;

    for (int pg = first_page; pg <= last_page && pg < TOTAL_PAGES; pg++)
        ward->page_table[pg] = -1;
}

void report_paging(WardSharedMemory *ward, int care_units, int patient_id)
{
    int pages_needed     = (care_units + PAGE_SIZE - 1) / PAGE_SIZE;
    int allocated_units  = pages_needed * PAGE_SIZE;
    int internal_frag    = allocated_units - care_units;

    printf("[Paging] Patient %d: needs %d units, allocated %d pages (%d units), "
           "internal fragmentation = %d unit(s)\n",
           patient_id, care_units, pages_needed, allocated_units, internal_frag);
    fflush(stdout);
}
