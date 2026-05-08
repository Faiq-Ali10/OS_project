#!/bin/bash
# ============================================================
# Project : Hospital Patient Triage & Bed Allocator
# Script  : start_hospital.sh
# Members : Muhammad Abdullah (24F-0613) , Faiq Ali (24F-0533)
# Purpose : Initialize shared memory, semaphores, FIFOs and
#           launch the admissions manager process
# Usage   : ./start_hospital.sh [--strategy best|first|worst]
# ============================================================

STRATEGY="best"

# Parse arguments
while [ $# -gt 0 ]; do
    case "$1" in
        --strategy)
            STRATEGY="$2"
            shift 2
            ;;
        *)
            shift
            ;;
    esac
done

echo "============================================"
echo "  Hospital Patient Triage & Bed Allocator"
echo "============================================"
echo "  Starting Hospital System..."
echo "  Allocation Strategy: $STRATEGY"
echo ""

# Clean up any leftover resources
rm -f /tmp/patient_intake_fifo /tmp/discharge_fifo
rm -f hospital.pid

# Create FIFOs
mkfifo /tmp/patient_intake_fifo 2>/dev/null
mkfifo /tmp/discharge_fifo 2>/dev/null

# Clean up any leftover shared memory / semaphores
rm -f /dev/shm/ward_shm 2>/dev/null
rm -f /dev/shm/sem.sem_icu_limit 2>/dev/null
rm -f /dev/shm/sem.sem_iso_limit 2>/dev/null
rm -f /dev/shm/sem.sem_queue_items 2>/dev/null
rm -f /dev/shm/sem.sem_queue_slots 2>/dev/null

# Launch admissions manager in background
./admissions --strategy "$STRATEGY" &
ADMISSIONS_PID=$!
echo $ADMISSIONS_PID > hospital.pid
sleep 1

# Verify it started
if kill -0 $ADMISSIONS_PID 2>/dev/null; then
    echo "  Hospital Started Successfully!"
    echo "  Admissions PID: $ADMISSIONS_PID"
    echo ""
    echo "  ┌──────────────────────────────────┐"
    echo "  │        WARD CAPACITY             │"
    echo "  ├──────────┬───────┬───────────────┤"
    echo "  │ Bed Type │ Count │ Care Units/Bed│"
    echo "  ├──────────┼───────┼───────────────┤"
    echo "  │ ICU      │   4   │      3        │"
    echo "  │ Isolation│   4   │      2        │"
    echo "  │ General  │  12   │      1        │"
    echo "  ├──────────┼───────┼───────────────┤"
    echo "  │ Total    │  20   │  32 units     │"
    echo "  └──────────┴───────┴───────────────┘"
    echo ""
    echo "  Use ./triage.sh <name> <age> <severity> to admit"
    echo "  Use ./stop_hospital.sh to shutdown"
    echo "============================================"
else
    echo "  ERROR: Admissions manager failed to start!"
    rm -f hospital.pid
    exit 1
fi
