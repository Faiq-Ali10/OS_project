# ============================================================
# Project : Hospital Patient Triage & Bed Allocator
# File    : Makefile
# Members : Muhammad Abdullah (24F-0613) , Faiq Ali (24F-0533)
# ============================================================

CC      = gcc
CFLAGS  = -Wall -Wextra -pthread
LDFLAGS = -lpthread -lrt

.PHONY: all clean run test

all: admissions patient_simulator
	@echo "Build complete."

admissions: admissions.c bed_allocator.c hospital.h bed_allocator.h
	$(CC) $(CFLAGS) -o admissions admissions.c bed_allocator.c $(LDFLAGS)

patient_simulator: patient_simulator.c hospital.h
	$(CC) $(CFLAGS) -o patient_simulator patient_simulator.c $(LDFLAGS)

clean:
	rm -f admissions patient_simulator hospital.pid
	rm -f schedule_log.txt memory_log.txt patient_records.dat
	rm -f /tmp/discharge_fifo /tmp/patient_intake_fifo
	@echo "Clean complete."

run:
	@chmod +x start_hospital.sh
	./start_hospital.sh

test:
	@chmod +x stress_test.sh
	./stress_test.sh
