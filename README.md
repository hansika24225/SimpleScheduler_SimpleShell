# 🚀 SimpleScheduler (Round Robin)

## 📌 Overview

This project implements a user-level process scheduler in C, consisting of two primary components:

* **SimpleShell** → Command-line interface for submitting jobs
* **SimpleScheduler** → Background scheduling daemon

The system simulates a **multi-core CPU environment**, where jobs are scheduled using a **Round Robin (RR)** algorithm.

Communication between the shell and scheduler is implemented using **two unidirectional pipes**, enabling reliable two-way communication.

---

## ⚙️ SimpleScheduler Implementation Details

The scheduler is implemented in a single file: `SimpleScheduler.c`.

* Operates on a **discrete time-sliced clock**
* Uses an infinite loop where each iteration = one **time slice (TSLICE)**

---

## 🧩 Data Structures

### 1. `History`

* Lightweight struct for inter-process communication
* Contains:

  * `pid`
  * `cmmd` (command name)
* Sent from shell → scheduler

---

### 2. `Job`

* Scheduler’s internal representation (similar to a PCB)

Contains:

* `pid`, `name` → identification
* `run_s`, `wait_s` → performance metrics
* `submission_s` → arrival time
* `finished` → process state

---

### 3. `JobReport`

* Stores final statistics of completed jobs
* Sent back to shell for summary output

---

## 🔄 Scheduling Loop

Each time slice executes the following steps:

### 1️⃣ Check for Finished Jobs

* Uses `kill(pid, 0)` to check process status
* If:

  * returns `-1` and `errno == ESRCH` → process terminated
* Move job → `finishjob_q`

---

### 2️⃣ Clean Ready Queue

* Remove all terminated jobs from `readyjob_q`
* Ensures only active jobs remain

---

### 3️⃣ Check for New Jobs

* Non-blocking `read()` from pipe
* `fcntl()` with `O_NONBLOCK` prevents blocking

Handles:

* New job → add to ready queue
* `pid == -1` → shutdown signal

---

### 4️⃣ Execute Round Robin Policy

#### Selection

* Select up to `NCPU` jobs from front of queue

#### Statistics Update

* Running jobs → increment `run_s`
* Waiting jobs → increment `wait_s`

#### Execution

* Send `SIGCONT` → resume execution
* Sleep for `TSLICE`

#### Preemption

* Send `SIGSTOP` → pause execution

---

### 5️⃣ Rotate Queue

* Move executed jobs to back of queue
* Ensures fairness

---

## ⚡ Signal Handling

### 🔹 Scheduler (`SIGINT`)

* Ignores `SIGINT` using `SIG_IGN`
* Prevents abrupt termination
* Shutdown controlled only via shell

---

### 🔹 Shell (`SIGINT`)

* Uses `sigaction()`
* Interrupts blocking calls (like `getline()`)
* Enables graceful shutdown

---

## 🧠 Key Features

* Preemptive Round Robin Scheduling
* Multi-core simulation (`NCPU`)
* Accurate runtime statistics tracking
* Robust inter-process communication (pipes)
* Graceful shutdown mechanism
* Non-blocking I/O handling

---

## 📊 Conclusion

This project successfully implements a **preemptive, multi-core Round Robin scheduler** at the user level.

Key strengths:

* Clear separation between shell and scheduler
* Robust communication using pipes
* Reliable signal handling
* Accurate lifecycle and performance tracking

---

## 👥 Group Details

**Group ID:** 102

### Members:

* **Anmol Saluja**
* **Hansika Singh**

---
