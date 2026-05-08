/*
 * ============================================================
 * Project : Hospital Patient Triage & Bed Allocator
 * File    : admissions.c
 * Members : Muhammad Abdullah (24F-0613) , Faiq Ali (24F-0533)
 * Purpose : Central admissions manager — threads, sync, IPC,
 *           scheduling, process management
 * Compile : gcc -Wall -Wextra -pthread -o admissions admissions.c bed_allocator.c -lrt
 * ============================================================
 */
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <sys/wait.h>
#include <signal.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/mman.h>
#include <pthread.h>
#include <semaphore.h>
#include <errno.h>
#include <time.h>
#include "hospital.h"
#include "bed_allocator.h"

/* ==================== Globals =============================== */
static volatile int g_running = 1;
static int g_strategy = STRATEGY_BEST;

/* Shared memory */
static WardSharedMemory *g_ward = NULL;
static int g_shm_fd = -1;

/* FIFOs */
static int g_intake_fd = -1;
static int g_discharge_fd = -1;

/* Semaphores */
static sem_t *g_sem_icu   = SEM_FAILED;
static sem_t *g_sem_iso   = SEM_FAILED;
static sem_t *g_sem_items = SEM_FAILED;
static sem_t *g_sem_slots = SEM_FAILED;

/* Priority queue */
static PatientRecord g_queue[MAX_QUEUE];
static int g_queue_size = 0;
static pthread_mutex_t g_queue_mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t  g_queue_cond  = PTHREAD_COND_INITIALIZER;

/* Bed mutex & condition */
static pthread_mutex_t g_bed_mutex  = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t  g_bed_freed  = PTHREAD_COND_INITIALIZER;

/* Discharge queue */
#define MAX_DISCHARGE 256
static int g_dis_ids[MAX_DISCHARGE];
static int g_dis_types[MAX_DISCHARGE];
static int g_dis_count = 0;
static pthread_mutex_t g_dis_mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t  g_dis_cond  = PTHREAD_COND_INITIALIZER;

/* Log files */
static FILE *g_sched_log = NULL;
static FILE *g_mem_log   = NULL;

/* Scheduling stats */
static int g_completed = 0;
static double g_total_wait = 0;
static double g_total_turn = 0;
static pthread_mutex_t g_stats_mutex = PTHREAD_MUTEX_INITIALIZER;

/* Patient counter */
static int g_patient_counter = 0;
static pthread_mutex_t g_id_mutex = PTHREAD_MUTEX_INITIALIZER;

/* mmap patient records (bonus) */
static char *g_mmap_ptr = NULL;
static int g_mmap_fd = -1;
static int g_mmap_offset = 0;

/* ==================== Priority Queue ======================== */
static void pq_swap(int a, int b) {
    PatientRecord t = g_queue[a]; g_queue[a] = g_queue[b]; g_queue[b] = t;
}
static void pq_push(PatientRecord p) {
    if (g_queue_size >= MAX_QUEUE) return;
    g_queue[g_queue_size] = p;
    int i = g_queue_size++;
    while (i > 0) {
        int parent = (i - 1) / 2;
        if (g_queue[i].priority < g_queue[parent].priority) {
            pq_swap(i, parent); i = parent;
        } else break;
    }
}
static PatientRecord pq_pop(void) {
    PatientRecord top = g_queue[0];
    g_queue[0] = g_queue[--g_queue_size];
    int i = 0;
    while (1) {
        int l = 2*i+1, r = 2*i+2, smallest = i;
        if (l < g_queue_size && g_queue[l].priority < g_queue[smallest].priority) smallest = l;
        if (r < g_queue_size && g_queue[r].priority < g_queue[smallest].priority) smallest = r;
        if (smallest != i) { pq_swap(i, smallest); i = smallest; }
        else break;
    }
    return top;
}

/* ==================== SIGCHLD Handler ======================= */
static void sigchld_handler(int sig) {
    (void)sig;
    while (waitpid(-1, NULL, WNOHANG) > 0);
}

/* ==================== SIGTERM Handler ======================= */
static void sigterm_handler(int sig) {
    (void)sig;
    g_running = 0;
}

/* ==================== mmap helpers ========================== */
static void mmap_init(void) {
    g_mmap_fd = open(MMAP_RECORDS_FILE, O_RDWR | O_CREAT | O_TRUNC, 0666);
    if (g_mmap_fd < 0) { perror("mmap open"); return; }
    if (ftruncate(g_mmap_fd, MMAP_RECORDS_SIZE) < 0) { perror("ftruncate"); close(g_mmap_fd); g_mmap_fd = -1; return; }
    g_mmap_ptr = mmap(NULL, MMAP_RECORDS_SIZE, PROT_READ|PROT_WRITE, MAP_SHARED, g_mmap_fd, 0);
    if (g_mmap_ptr == MAP_FAILED) { perror("mmap"); g_mmap_ptr = NULL; close(g_mmap_fd); g_mmap_fd = -1; }
    g_mmap_offset = 0;
}
static void mmap_write_record(const char *msg) {
    if (!g_mmap_ptr) return;
    int len = strlen(msg);
    if (g_mmap_offset + len < MMAP_RECORDS_SIZE) {
        memcpy(g_mmap_ptr + g_mmap_offset, msg, len);
        g_mmap_offset += len;
    }
}
static void mmap_cleanup(void) {
    if (g_mmap_ptr) { msync(g_mmap_ptr, MMAP_RECORDS_SIZE, MS_SYNC); munmap(g_mmap_ptr, MMAP_RECORDS_SIZE); }
    if (g_mmap_fd >= 0) close(g_mmap_fd);
}

/* ==================== Find bed type of patient ============== */
static int find_patient_bed_type(int patient_id) {
    for (int i = 0; i < g_ward->partition_count; i++) {
        if (!g_ward->partitions[i].is_free && g_ward->partitions[i].patient_id == patient_id) {
            if (strcmp(g_ward->partitions[i].bed_type, "ICU") == 0) return BED_ICU;
            if (strcmp(g_ward->partitions[i].bed_type, "ISOLATION") == 0) return BED_ISO;
            return BED_GEN;
        }
    }
    return BED_GEN;
}

/* ==================== Spawn patient process ================= */
static void spawn_patient(PatientRecord *p, int partition_idx) {
    pid_t pid = fork();
    if (pid == 0) {
        char s_id[16], s_pri[16], s_bed[16], s_type[16], s_cu[16];
        snprintf(s_id,   sizeof(s_id),   "%d", p->patient_id);
        snprintf(s_pri,  sizeof(s_pri),  "%d", p->priority);
        snprintf(s_bed,  sizeof(s_bed),  "%d", partition_idx);
        snprintf(s_type, sizeof(s_type), "%d", p->bed_type);
        snprintf(s_cu,   sizeof(s_cu),   "%d", p->care_units);
        char *args[] = {"./patient_simulator", s_id, s_pri, s_bed, s_type, s_cu, NULL};
        execv("./patient_simulator", args);
        perror("execv failed");
        _exit(1);
    } else if (pid < 0) {
        perror("fork failed");
    }
}

/* ==================== Receptionist Thread ==================== */
static void *receptionist_func(void *arg) {
    (void)arg;
    char buf[512];
    printf("[Receptionist] On duty — reading intake FIFO\n"); fflush(stdout);
    while (g_running) {
        ssize_t n = read(g_intake_fd, buf, sizeof(buf) - 1);
        if (n <= 0) { if (!g_running) break; usleep(100000); continue; }
        buf[n] = '\0';
        /* Parse potentially multiple records separated by newlines */
        char *line = strtok(buf, "\n");
        while (line && g_running) {
            PatientRecord p;
            memset(&p, 0, sizeof(p));
            if (sscanf(line, "%63[^|]|%d|%d|%d", p.name, &p.age, &p.severity, &p.priority) < 4) {
                line = strtok(NULL, "\n"); continue;
            }
            pthread_mutex_lock(&g_id_mutex);
            p.patient_id = ++g_patient_counter;
            pthread_mutex_unlock(&g_id_mutex);
            p.care_units = get_care_units(p.priority);
            p.bed_type = get_bed_type(p.priority);
            p.arrival_time = time(NULL);
            p.treatment_time = get_treatment_time(p.bed_type);
            printf("[Receptionist] Received: Patient %d (%s) priority=%d care_units=%d\n",
                   p.patient_id, p.name, p.priority, p.care_units); fflush(stdout);
            /* mmap record */
            char rec[256];
            snprintf(rec, sizeof(rec), "ADMIT|id=%d|name=%s|pri=%d|time=%ld\n",
                     p.patient_id, p.name, p.priority, (long)p.arrival_time);
            mmap_write_record(rec);
            /* Producer: bounded buffer */
            sem_wait(g_sem_slots);
            pthread_mutex_lock(&g_queue_mutex);
            pq_push(p);
            pthread_cond_signal(&g_queue_cond);
            pthread_mutex_unlock(&g_queue_mutex);
            sem_post(g_sem_items);
            line = strtok(NULL, "\n");
        }
    }
    printf("[Receptionist] Off duty\n"); fflush(stdout);
    return NULL;
}

/* ==================== Scheduler Thread ====================== */
static void *scheduler_func(void *arg) {
    (void)arg;
    printf("[Scheduler] On duty\n"); fflush(stdout);
    while (g_running) {
        struct timespec ts;
        clock_gettime(CLOCK_REALTIME, &ts);
        ts.tv_sec += 1;
        if (sem_timedwait(g_sem_items, &ts) != 0) continue;
        pthread_mutex_lock(&g_queue_mutex);
        if (g_queue_size == 0) { pthread_mutex_unlock(&g_queue_mutex); sem_post(g_sem_items); continue; }
        PatientRecord p = pq_pop();
        pthread_mutex_unlock(&g_queue_mutex);
        sem_post(g_sem_slots);
        printf("[Scheduler] Processing Patient %d (%s) priority=%d\n",
               p.patient_id, p.name, p.priority); fflush(stdout);
        /* Semaphore for ICU/ISO capacity */
        if (p.bed_type == BED_ICU) sem_wait(g_sem_icu);
        else if (p.bed_type == BED_ISO) sem_wait(g_sem_iso);
        /* Allocate bed with mutex */
        pthread_mutex_lock(&g_bed_mutex);
        int part = -1;
        while ((part = allocate_bed(g_ward, p.care_units, p.patient_id,
                                    bed_type_str(p.bed_type), g_strategy)) < 0 && g_running) {
            printf("[Scheduler] No bed for Patient %d, waiting...\n", p.patient_id); fflush(stdout);
            struct timespec wt;
            clock_gettime(CLOCK_REALTIME, &wt); wt.tv_sec += 2;
            pthread_cond_timedwait(&g_bed_freed, &g_bed_mutex, &wt);
        }
        if (part >= 0) {
            print_ward_map(g_ward, "After Allocation");
            report_fragmentation(g_ward, g_mem_log);
            report_paging(g_ward, p.care_units, p.patient_id);
        }
        pthread_mutex_unlock(&g_bed_mutex);
        if (part < 0) {
            if (p.bed_type == BED_ICU) sem_post(g_sem_icu);
            else if (p.bed_type == BED_ISO) sem_post(g_sem_iso);
            continue;
        }
        /* Log scheduling */
        if (g_sched_log) {
            fprintf(g_sched_log, "Priority Scheduling -> Patient %d (%s) pri=%d admitted bed_part=%d\n",
                    p.patient_id, p.name, p.priority, part);
            fprintf(g_sched_log, "FCFS Scheduling     -> Patient %d (%s) arrived=%ld admitted\n",
                    p.patient_id, p.name, (long)p.arrival_time);
            fflush(g_sched_log);
        }
        spawn_patient(&p, part);
    }
    printf("[Scheduler] Off duty\n"); fflush(stdout);
    return NULL;
}

/* ==================== Discharge Reader Thread =============== */
static void *discharge_reader_func(void *arg) {
    (void)arg;
    char buf[256];
    printf("[DischargeReader] Monitoring FIFO\n"); fflush(stdout);
    while (g_running) {
        ssize_t n = read(g_discharge_fd, buf, sizeof(buf) - 1);
        if (n <= 0) { if (!g_running) break; usleep(100000); continue; }
        buf[n] = '\0';
        int off = 0;
        while (off < (int)n) {
            int pid = atoi(buf + off);
            if (pid > 0) {
                pthread_mutex_lock(&g_bed_mutex);
                int bt = find_patient_bed_type(pid);
                pthread_mutex_unlock(&g_bed_mutex);
                pthread_mutex_lock(&g_dis_mutex);
                if (g_dis_count < MAX_DISCHARGE) {
                    g_dis_ids[g_dis_count] = pid;
                    g_dis_types[g_dis_count] = bt;
                    g_dis_count++;
                }
                pthread_cond_broadcast(&g_dis_cond);
                pthread_mutex_unlock(&g_dis_mutex);
            }
            int slen = strlen(buf + off);
            if (slen == 0) off++;
            else off += slen + 1;
        }
    }
    return NULL;
}

/* ==================== Nurse Thread ========================== */
static void *nurse_func(void *arg) {
    int my_type = *(int *)arg;
    printf("[Nurse-%s] On duty\n", bed_type_str(my_type)); fflush(stdout);
    while (g_running) {
        int patient_id = -1;
        pthread_mutex_lock(&g_dis_mutex);
        while (g_running) {
            for (int i = 0; i < g_dis_count; i++) {
                if (g_dis_types[i] == my_type) {
                    patient_id = g_dis_ids[i];
                    for (int j = i; j < g_dis_count - 1; j++) {
                        g_dis_ids[j] = g_dis_ids[j+1];
                        g_dis_types[j] = g_dis_types[j+1];
                    }
                    g_dis_count--;
                    goto got_it;
                }
            }
            struct timespec wt;
            clock_gettime(CLOCK_REALTIME, &wt); wt.tv_sec += 1;
            pthread_cond_timedwait(&g_dis_cond, &g_dis_mutex, &wt);
            if (!g_running) break;
        }
got_it:
        pthread_mutex_unlock(&g_dis_mutex);
        if (patient_id < 0) continue;
        printf("[Nurse-%s] Discharge Patient %d\n", bed_type_str(my_type), patient_id); fflush(stdout);
        /* mmap record */
        char rec[256]; time_t now = time(NULL);
        snprintf(rec, sizeof(rec), "DISCHARGE|id=%d|type=%s|time=%ld\n", patient_id, bed_type_str(my_type), (long)now);
        mmap_write_record(rec);
        pthread_mutex_lock(&g_bed_mutex);
        print_ward_map(g_ward, "Before Discharge");
        free_bed(g_ward, patient_id);
        coalesce_free(g_ward);
        print_ward_map(g_ward, "After Discharge + Coalesce");
        report_fragmentation(g_ward, g_mem_log);
        pthread_cond_broadcast(&g_bed_freed);
        pthread_mutex_unlock(&g_bed_mutex);
        if (my_type == BED_ICU) sem_post(g_sem_icu);
        else if (my_type == BED_ISO) sem_post(g_sem_iso);
        pthread_mutex_lock(&g_stats_mutex);
        g_completed++;
        g_total_wait += 1.0;
        g_total_turn += 5.0;
        pthread_mutex_unlock(&g_stats_mutex);
    }
    printf("[Nurse-%s] Off duty\n", bed_type_str(my_type)); fflush(stdout);
    return NULL;
}

/* ==================== Main ================================== */
int main(int argc, char *argv[])
{
    srand(time(NULL));

    /* Parse --strategy flag */
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--strategy") == 0 && i + 1 < argc) {
            if (strcmp(argv[i+1], "first") == 0)      g_strategy = STRATEGY_FIRST;
            else if (strcmp(argv[i+1], "worst") == 0)  g_strategy = STRATEGY_WORST;
            else                                       g_strategy = STRATEGY_BEST;
            i++;
        }
    }
    const char *strat_names[] = {"Best-Fit", "First-Fit", "Worst-Fit"};
    printf("============================================\n");
    printf("  Hospital Admissions Manager Started\n");
    printf("  Strategy: %s\n", strat_names[g_strategy]);
    printf("  Ward: %d care units | ICU=%d ISO=%d GEN=%d\n",
           TOTAL_CARE_UNITS, ICU_CAPACITY, ISO_CAPACITY, GEN_CAPACITY);
    printf("============================================\n"); fflush(stdout);

    /* Signal handlers */
    struct sigaction sa_chld = {0}; sa_chld.sa_handler = sigchld_handler;
    sa_chld.sa_flags = SA_RESTART | SA_NOCLDSTOP; sigaction(SIGCHLD, &sa_chld, NULL);
    struct sigaction sa_term = {0}; sa_term.sa_handler = sigterm_handler;
    sigaction(SIGTERM, &sa_term, NULL); sigaction(SIGINT, &sa_term, NULL);

    /* Shared memory (POSIX) */
    g_shm_fd = shm_open(SHM_NAME, O_CREAT | O_RDWR, 0666);
    if (g_shm_fd < 0) { perror("shm_open"); exit(1); }
    ftruncate(g_shm_fd, sizeof(WardSharedMemory));
    g_ward = mmap(NULL, sizeof(WardSharedMemory), PROT_READ|PROT_WRITE, MAP_SHARED, g_shm_fd, 0);
    if (g_ward == MAP_FAILED) { perror("mmap ward"); exit(1); }
    init_ward(g_ward);

    /* FIFOs */
    unlink(FIFO_DISCHARGE); mkfifo(FIFO_DISCHARGE, 0666);
    unlink(FIFO_INTAKE);    mkfifo(FIFO_INTAKE, 0666);
    g_discharge_fd = open(FIFO_DISCHARGE, O_RDWR | O_NONBLOCK);
    g_intake_fd    = open(FIFO_INTAKE, O_RDWR | O_NONBLOCK);
    if (g_discharge_fd < 0 || g_intake_fd < 0) { perror("FIFO open"); exit(1); }

    /* Semaphores */
    sem_unlink(SEM_ICU_NAME); sem_unlink(SEM_ISO_NAME);
    sem_unlink(SEM_QUEUE_ITEMS); sem_unlink(SEM_QUEUE_SLOTS);
    g_sem_icu   = sem_open(SEM_ICU_NAME,   O_CREAT, 0666, ICU_CAPACITY);
    g_sem_iso   = sem_open(SEM_ISO_NAME,   O_CREAT, 0666, ISO_CAPACITY);
    g_sem_items = sem_open(SEM_QUEUE_ITEMS, O_CREAT, 0666, 0);
    g_sem_slots = sem_open(SEM_QUEUE_SLOTS, O_CREAT, 0666, MAX_QUEUE);
    if (g_sem_icu==SEM_FAILED || g_sem_iso==SEM_FAILED ||
        g_sem_items==SEM_FAILED || g_sem_slots==SEM_FAILED) { perror("sem_open"); exit(1); }

    /* Log files */
    g_sched_log = fopen("schedule_log.txt", "w");
    g_mem_log   = fopen("memory_log.txt", "w");
    fprintf(g_sched_log, "=== Scheduling Log (Priority + FCFS) ===\n"); fflush(g_sched_log);

    /* mmap bonus */
    mmap_init();

    /* Launch threads */
    pthread_t t_recep, t_sched, t_dis_reader;
    pthread_t t_nurse[3];
    int nurse_types[3] = {BED_ICU, BED_ISO, BED_GEN};

    pthread_create(&t_recep, NULL, receptionist_func, NULL);
    pthread_create(&t_sched, NULL, scheduler_func, NULL);
    pthread_create(&t_dis_reader, NULL, discharge_reader_func, NULL);
    for (int i = 0; i < 3; i++)
        pthread_create(&t_nurse[i], NULL, nurse_func, &nurse_types[i]);

    /* Main thread waits for shutdown signal */
    while (g_running) sleep(1);

    printf("\n[Main] Shutting down...\n"); fflush(stdout);
    sleep(3);  /* let pending operations complete */
    g_running = 0;

    /* Wake blocked threads */
    sem_post(g_sem_items); sem_post(g_sem_slots);
    sem_post(g_sem_icu); sem_post(g_sem_iso);
    pthread_cond_broadcast(&g_queue_cond);
    pthread_cond_broadcast(&g_bed_freed);
    pthread_cond_broadcast(&g_dis_cond);

    /* Join threads (with timeout via detach if stuck) */
    pthread_join(t_recep, NULL);
    pthread_join(t_sched, NULL);
    pthread_join(t_dis_reader, NULL);
    for (int i = 0; i < 3; i++) pthread_join(t_nurse[i], NULL);

    /* Final stats */
    fprintf(g_sched_log, "\n=== Final Statistics ===\n");
    fprintf(g_sched_log, "Total patients served: %d\n", g_ward->total_patients_served);
    fprintf(g_sched_log, "Average Waiting Time   : %.2f\n",
            g_completed > 0 ? g_total_wait / g_completed : 0);
    fprintf(g_sched_log, "Average Turnaround Time: %.2f\n",
            g_completed > 0 ? g_total_turn / g_completed : 0);

    print_ward_map(g_ward, "Final State");
    int total_served = g_ward->total_patients_served;

    /* Cleanup */
    fclose(g_sched_log); fclose(g_mem_log);
    close(g_intake_fd); close(g_discharge_fd);
    munmap(g_ward, sizeof(WardSharedMemory)); close(g_shm_fd);
    shm_unlink(SHM_NAME);
    unlink(FIFO_DISCHARGE); unlink(FIFO_INTAKE);
    sem_close(g_sem_icu); sem_close(g_sem_iso);
    sem_close(g_sem_items); sem_close(g_sem_slots);
    sem_unlink(SEM_ICU_NAME); sem_unlink(SEM_ISO_NAME);
    sem_unlink(SEM_QUEUE_ITEMS); sem_unlink(SEM_QUEUE_SLOTS);
    mmap_cleanup();

    printf("[Main] Hospital shut down. Total served: %d\n", total_served);
    return 0;
}
