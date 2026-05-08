#!/bin/bash
# ============================================================
# Project : Hospital Patient Triage & Bed Allocator
# Script  : stress_test.sh
# Members : Muhammad Abdullah (24F-0613) , Faiq Ali (24F-0533)
# Purpose : Automated stress test — spawn 20 patients in
#           rapid succession with varying severities
# Usage   : ./stress_test.sh
# ============================================================

echo "============================================"
echo "  STRESS TEST — 20 Rapid Patient Arrivals"
echo "============================================"

# Check if hospital is running
if [ ! -f hospital.pid ]; then
    echo "Hospital not running! Starting it first..."
    ./start_hospital.sh
    sleep 2
fi

if [ ! -p /tmp/patient_intake_fifo ]; then
    echo "Error: Intake FIFO not found. Is the hospital running?"
    exit 1
fi

# Patient names pool
NAMES=("Alice" "Bob" "Charlie" "Diana" "Eve"
       "Frank" "Grace" "Henry" "Ivy" "Jack"
       "Kate" "Leo" "Mia" "Noah" "Olivia"
       "Paul" "Quinn" "Rose" "Sam" "Tina")

echo ""
echo "Sending 20 patients..."
echo ""

for i in $(seq 1 20); do
    name="${NAMES[$((i-1))]}"
    age=$(( RANDOM % 80 + 18 ))             # 18-97
    severity=$(( RANDOM % 10 + 1 ))         # 1-10

    # Compute priority (same logic as triage.sh)
    if [ "$severity" -ge 9 ]; then
        priority=1
    elif [ "$severity" -ge 7 ]; then
        priority=2
    elif [ "$severity" -ge 5 ]; then
        priority=3
    elif [ "$severity" -ge 3 ]; then
        priority=4
    else
        priority=5
    fi

    record="$name|$age|$severity|$priority"
    echo "  [$i/20] $name (age=$age, sev=$severity, pri=$priority)"
    echo "$record" > /tmp/patient_intake_fifo

    # Small delay to avoid FIFO buffer issues
    sleep 0.2
done

echo ""
echo "============================================"
echo "  All 20 patients sent!"
echo "  Monitor output in the admissions terminal."
echo "  Wait ~20s for all treatments to complete."
echo "  Then run: ./stop_hospital.sh"
echo "============================================"
