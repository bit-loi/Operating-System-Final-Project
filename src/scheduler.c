#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "platform.h"
#include "scheduler.h"
#include "util.h"

#define EPS 1e-6
#define MAX_ROUNDS 5000
#define FPS 20

int wait_entry_compare(const void *left, const void *right)
{
    const WaitEntry *a = left;
    const WaitEntry *b = right;

    if (a->due < b->due)
        return -1;
    if (a->due > b->due)
        return 1;
    return strcmp(a->id, b->id);
}

static void queue_push(Sim *sim, int pid)
{
    sim->queue[sim->queue_count++] = pid;
}

static int queue_pop(Sim *sim)
{
    int pid = sim->queue[0];

    --sim->queue_count;
    memmove(sim->queue, sim->queue + 1, sizeof(int) * (size_t)sim->queue_count);
    return pid;
}

static void wait_push(Sim *sim, double due, int pid)
{
    WaitEntry *entry = &sim->wait[sim->wait_count++];

    entry->due = due;
    entry->pid = pid;
    entry->id = sim->procs[pid].id;
}

/* Move every process whose I/O has finished to the back of the ready queue. */
static void sim_wake(Sim *sim)
{
    int kept = 0;

    qsort(sim->wait, (size_t)sim->wait_count, sizeof(WaitEntry), wait_entry_compare);
    for (int i = 0; i < sim->wait_count; ++i) {
        if (sim->wait[i].due <= sim->time + EPS)
            queue_push(sim, sim->wait[i].pid);
        else
            sim->wait[kept++] = sim->wait[i];
    }
    sim->wait_count = kept;
}

static void rounds_push(Sim *sim, const Round *round)
{
    if (sim->round_count == sim->round_capacity) {
        sim->round_capacity *= 2;
        sim->rounds = xrealloc(sim->rounds,
                               sizeof(Round) * (size_t)sim->round_capacity);
    }
    sim->rounds[sim->round_count++] = *round;
}

/*
 * Advance simulated time to target. With a view attached, time moves in small
 * steps so the animation can be drawn and I/O completions can be shown.
 */
static void sim_advance(Sim *sim, double target, int run, double start, double usage)
{
    if (sim->view && sim->speed > 0.0) {
        double step = sim->speed / FPS;

        while (sim->time < target - EPS) {
            double next = fmin(target, sim->time + step);

            sleep_seconds((next - sim->time) / sim->speed);
            sim->time = next;
            sim_wake(sim);
            sim->view(sim, run, start, usage, sim->view_ctx);
        }
    }
    sim->time = rnd(target);
    sim_wake(sim);
}

static Result sim_result(Sim *sim)
{
    Result result;
    FloatSum sum_wt = {0.0, 0.0};
    FloatSum sum_tat = {0.0, 0.0};
    FloatSum sum_ct = {0.0, 0.0};
    FloatSum sum_cpu = {0.0, 0.0};

    memset(&result, 0, sizeof(result));
    result.name = sim->name;
    result.dynamic = sim->dynamic;
    result.rounds = sim->rounds;
    result.round_count = sim->round_count;
    result.per = xmalloc(sizeof(PerProc) * (size_t)sim->proc_count);
    result.per_count = sim->proc_count;

    for (int i = 0; i < sim->proc_count; ++i) {
        SimProc *proc = &sim->procs[i];
        PerProc *entry = &result.per[i];
        FloatSum cpu = {0.0, 0.0};
        FloatSum io = {0.0, 0.0};

        for (int j = 0; j < proc->ncpu; ++j)
            sum_add(&cpu, proc->cpu[j]);
        for (int j = 0; j < proc->nio; ++j)
            sum_add(&io, proc->io[j]);

        snprintf(entry->id, sizeof(entry->id), "%s", proc->id);
        entry->ct = proc->ct;
        entry->tat = proc->ct;
        entry->cpu = sum_value(&cpu);
        entry->io = sum_value(&io);
        entry->wt = rnd(proc->ct - entry->cpu - entry->io);

        sum_add(&sum_wt, entry->wt);
        sum_add(&sum_tat, entry->tat);
        sum_add(&sum_ct, entry->ct);
        sum_add(&sum_cpu, entry->cpu);
        if (entry->ct > result.total_ct)
            result.total_ct = entry->ct;
    }

    result.avg_wt = sum_value(&sum_wt) / sim->proc_count;
    result.avg_tat = sum_value(&sum_tat) / sim->proc_count;
    result.avg_ct = sum_value(&sum_ct) / sim->proc_count;
    result.total_cpu = sum_value(&sum_cpu);
    return result;
}

/*
 * Dynamic RR rule: the new quantum applies to the next round and is based on
 * the reported CPU utilization of the round that just finished.
 */
static void adjust_quantum(Sim *sim, Round *round)
{
    double util = sim->utils[(round->round - 1) % sim->utils_count];

    round->util = util;
    round->adjustment = util < 40.0 ? "Increase q"
                      : util <= 80.0 ? "Acceptable"
                                     : "Decrease q";
    sim->quantum = rnd(sim->quantum * (util < 40.0 ? 1.2
                                     : util <= 80.0 ? 1.0
                                                    : 0.8));
    round->new_quantum = sim->quantum;
}

/* Update process state after its time slice or burst ends. */
static const char *advance_process(Sim *sim, int pid)
{
    SimProc *proc = &sim->procs[pid];

    if (proc->rem <= EPS) {
        if (proc->stage == proc->ncpu - 1) {
            proc->ct = sim->time;
            return "Completed";
        }
        wait_push(sim, rnd(sim->time + proc->io[proc->stage]), pid);
        ++proc->stage;
        proc->rem = proc->cpu[proc->stage];
        return "Moved to I/O";
    }
    queue_push(sim, pid);
    return "Preempted";
}

static void record_round(Sim *sim, int pid, double start, double usage,
                         const char *status)
{
    Round round;

    memset(&round, 0, sizeof(round));
    round.round = sim->round_count + 1;
    round.pid = pid;
    snprintf(round.id, sizeof(round.id), "%s", sim->procs[pid].id);
    round.quantum = sim->quantum;
    round.usage = usage;
    round.start = start;
    round.end = sim->time;
    round.remaining = strcmp(status, "Preempted") == 0 ? sim->procs[pid].rem : 0.0;
    round.status = status;

    if (sim->dynamic)
        adjust_quantum(sim, &round);

    rounds_push(sim, &round);
}

static double earliest_wait_due(const Sim *sim)
{
    double earliest = sim->wait[0].due;

    for (int i = 1; i < sim->wait_count; ++i) {
        if (sim->wait[i].due < earliest)
            earliest = sim->wait[i].due;
    }
    return earliest;
}

static void sim_run(Sim *sim)
{
    while (sim->queue_count > 0 || sim->wait_count > 0) {
        int pid;
        SimProc *proc;
        double usage;
        double start;
        const char *status;

        /* No ready process: jump straight to the next I/O completion. */
        if (sim->queue_count == 0) {
            sim_advance(sim, earliest_wait_due(sim), -1, 0.0, 1.0);
            continue;
        }
        if (sim->round_count >= MAX_ROUNDS)
            die("too many rounds (possible infinite loop).");

        pid = queue_pop(sim);
        proc = &sim->procs[pid];
        usage = rnd(fmin(sim->quantum, proc->rem));
        start = sim->time;
        sim_advance(sim, start + usage, pid, start, usage);
        proc->rem = rnd(proc->rem - usage);

        status = advance_process(sim, pid);
        record_round(sim, pid, start, usage, status);

        if (sim->view && sim->speed > 0.0)
            sim->view(sim, -1, 0.0, 1.0, sim->view_ctx);
    }
}

Result simulate(const char *name, bool dynamic, const Proc *procs, int proc_count,
                const SimConfig *config)
{
    Sim sim;
    Result result;

    memset(&sim, 0, sizeof(sim));
    sim.name = name;
    sim.dynamic = dynamic;
    sim.quantum = config->quantum;
    sim.utils = config->utils;
    sim.utils_count = config->utils_count;
    sim.speed = config->speed;
    sim.view = config->view;
    sim.view_ctx = config->view_ctx;
    sim.proc_count = proc_count;
    sim.procs = xmalloc(sizeof(SimProc) * (size_t)proc_count);
    for (int i = 0; i < proc_count; ++i) {
        snprintf(sim.procs[i].id, sizeof(sim.procs[i].id), "%s", procs[i].id);
        sim.procs[i].cpu = procs[i].cpu;
        sim.procs[i].ncpu = procs[i].ncpu;
        sim.procs[i].io = procs[i].io;
        sim.procs[i].nio = procs[i].nio;
        sim.procs[i].stage = 0;
        sim.procs[i].rem = procs[i].cpu[0];
        sim.procs[i].ct = 0.0;
    }

    sim.queue = xmalloc(sizeof(int) * (size_t)proc_count);
    sim.wait = xmalloc(sizeof(WaitEntry) * (size_t)proc_count);
    for (int i = 0; i < proc_count; ++i)
        sim.queue[sim.queue_count++] = i;

    sim.round_capacity = 64;
    sim.rounds = xmalloc(sizeof(Round) * (size_t)sim.round_capacity);

    sim_run(&sim);
    result = sim_result(&sim);

    free(sim.queue);
    free(sim.wait);
    free(sim.procs);
    return result;
}

void result_free(Result *result)
{
    free(result->rounds);
    free(result->per);
    memset(result, 0, sizeof(*result));
}
