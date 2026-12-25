#ifndef SCHEDULER_H
#define SCHEDULER_H

#include <stdbool.h>

#include "process.h"

typedef struct {
    double due;
    int pid;
    const char *id;
} WaitEntry;

/* One scheduled time slice, used by reports and the live view. */
typedef struct {
    int round;
    int pid;
    char id[16];
    double quantum;
    double usage;
    double util;
    double new_quantum;
    double start;
    double end;
    double remaining;
    const char *adjustment;
    const char *status;
} Round;

/* Runtime state of a process inside one simulation run. */
typedef struct {
    char id[16];
    const double *cpu; /* CPU burst lengths, borrowed from Proc */
    int ncpu;
    const double *io; /* I/O burst lengths, borrowed from Proc */
    int nio;
    int stage; /* index of the current CPU burst */
    double rem; /* remaining time of the current CPU burst */
    double ct;  /* completion time */
} SimProc;

struct Sim;
typedef struct Sim Sim;

/*
 * Optional observer called once per animation frame. run is the index of the
 * process currently on the CPU, or -1 while idle.
 */
typedef void (*SimViewFn)(const Sim *sim, int run, double start, double usage,
                          void *ctx);

/*
 * Simulation state. The scheduler owns the data; views such as liveview only
 * read it while a run is in progress.
 */
struct Sim {
    const char *name;
    bool dynamic;
    double quantum;
    const double *utils;
    int utils_count;
    double speed;
    SimProc *procs;
    int proc_count;
    int *queue;
    int queue_count;
    WaitEntry *wait;
    int wait_count;
    double time;
    Round *rounds;
    int round_count;
    int round_capacity;
    SimViewFn view;
    void *view_ctx;
};

typedef struct {
    char id[16];
    double ct;
    double tat;
    double cpu;
    double io;
    double wt;
} PerProc;

/* Output of one simulation run. Owns rounds and per. */
typedef struct {
    const char *name;
    bool dynamic;
    Round *rounds;
    int round_count;
    PerProc *per;
    int per_count;
    double avg_wt;
    double avg_tat;
    double avg_ct;
    double total_ct;
    double total_cpu;
} Result;

typedef struct {
    double quantum;
    const double *utils;
    int utils_count;
    double speed;
    SimViewFn view;
    void *view_ctx;
} SimConfig;

/* Order wait entries by wake-up time, then process ID. */
int wait_entry_compare(const void *left, const void *right);

/* Run one simulation. The caller keeps ownership of procs. */
Result simulate(const char *name, bool dynamic, const Proc *procs, int proc_count,
                const SimConfig *config);

/* Release memory owned by a Result. */
void result_free(Result *result);

#endif
