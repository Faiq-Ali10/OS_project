#!/bin/bash
# ============================================================
# Project : Hospital Patient Triage & Bed Allocator
# Script  : stop_hospital.sh
# Members : Muhammad Abdullah (24F-0613) , Faiq Ali (24F-0533)
# Purpose : Gracefully stop the hospital system, clean up
#           shared memory, semaphores, and FIFOs
# Usage   : ./stop_hospital.sh
# ============================================================

echo "============================================"
echo "  Stopping Hospital System..."
echo "============================================"

if [ ! -f hospital.pid ]; then
    echo "  Hospital is not running! (no PID file)"
    exit 1
fi

PID=$(cat hospital.pid)

# Send SIGTERM for graceful shutdown
if kill -0 "$PID" 2>/dev/null; then
    echo "  Sending SIGTERM to admissions (PID $PID)..."
    kill -TERM "$PID" 2>/dev/null
    sleep 3

    # Force kill if still running
    if kill -0 "$PID" 2>/dev/null; then
        echo "  Process still running, sending SIGKILL..."
        kill -9 "$PID" 2>/dev/null
        sleep 1
    fi
else
    echo "  Admissions process (PID $PID) already stopped."
fi

# Kill any remaining patient_simulator processes
pkill -f "./patient_simulator" 2>/dev/null

# Clean up PID file
rm -f hospital.pid

# Clean up FIFOs
rm -f /tmp/patient_intake_fifo
rm -f /tmp/discharge_fifo
echo "  FIFOs removed."

# Clean up shared memory
rm -f /dev/shm/ward_shm 2>/dev/null
echo "  Shared memory cleaned."

# Clean up named semaphores
rm -f /dev/shm/sem.sem_icu_limit 2>/dev/null
rm -f /dev/shm/sem.sem_iso_limit 2>/dev/null
rm -f /dev/shm/sem.sem_queue_items 2>/dev/null
rm -f /dev/shm/sem.sem_queue_slots 2>/dev/null
echo "  Semaphores unlinked."

# Print summary
echo ""
echo "  ┌──────────────────────────────────┐"
echo "  │       SHUTDOWN SUMMARY           │"
echo "  ├──────────────────────────────────┤"

if [ -f schedule_log.txt ]; then
    echo "  │ Schedule log: schedule_log.txt  │"
    tail -5 schedule_log.txt | while read -r line; do
        printf "  │  %-32s│\n" "$line"
    done
fi

if [ -f memory_log.txt ]; then
    echo "  │ Memory log  : memory_log.txt   │"
fi

echo "  │ All resources cleaned.          │"
echo "  └──────────────────────────────────┘"
echo ""
echo "  Hospital Stopped Successfully."
echo "============================================"
