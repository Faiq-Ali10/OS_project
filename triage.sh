#!/bin/bash
# ============================================================
# Project : Hospital Patient Triage & Bed Allocator
# Script  : triage.sh
# Members : Muhammad Abdullah (24F-0613) , Faiq Ali (24F-0533)
# Purpose : Compute triage priority and pipe patient data
#           to admissions via the intake FIFO
# Usage   : ./triage.sh <name> <age> <severity 1-10>
# ============================================================

# ---- Input validation ----
if [ $# -ne 3 ]; then
    echo "Usage: ./triage.sh <name> <age> <severity>"
    exit 1
fi

name="$1"
age="$2"
severity="$3"

# Validate name is non-empty
if [ -z "$name" ]; then
    echo "Error: Name must not be empty"
    exit 1
fi

# Validate age is numeric and positive
if ! [[ "$age" =~ ^[0-9]+$ ]] || [ "$age" -lt 1 ] || [ "$age" -gt 150 ]; then
    echo "Error: Age must be a number between 1 and 150"
    exit 1
fi

# Validate severity is 1-10
if ! [[ "$severity" =~ ^[0-9]+$ ]] || [ "$severity" -lt 1 ] || [ "$severity" -gt 10 ]; then
    echo "Error: Severity must be between 1 and 10"
    exit 1
fi

# ---- Compute triage priority (1-5) from severity (1-10) ----
if [ "$severity" -ge 9 ]; then
    priority=1    # Critical → ICU
elif [ "$severity" -ge 7 ]; then
    priority=2    # Severe → ICU
elif [ "$severity" -ge 5 ]; then
    priority=3    # Moderate → Isolation
elif [ "$severity" -ge 3 ]; then
    priority=4    # Mild → General
else
    priority=5    # Minor → General
fi

record="$name|$age|$severity|$priority"

echo "=========================================="
echo "  TRIAGE REPORT"
echo "=========================================="
echo "  Patient : $name"
echo "  Age     : $age"
echo "  Severity: $severity / 10"
echo "  Priority: $priority (1=Critical, 5=Minor)"
echo "  Record  : $record"
echo "=========================================="

# ---- Send to admissions via intake FIFO ----
if [ ! -p /tmp/patient_intake_fifo ]; then
    echo "Error: Hospital not running! (intake FIFO not found)"
    exit 1
fi

# Check if admissions process is actually alive
if [ -f hospital.pid ]; then
    PID=$(cat hospital.pid)
    if ! kill -0 "$PID" 2>/dev/null; then
        echo "Error: Admissions process (PID $PID) is not running!"
        echo "Please run ./start_hospital.sh first."
        exit 1
    fi
else
    echo "Error: hospital.pid not found. Is the hospital running?"
    echo "Please run ./start_hospital.sh first."
    exit 1
fi

echo "$record" > /tmp/patient_intake_fifo
echo "Patient data sent to admissions."
