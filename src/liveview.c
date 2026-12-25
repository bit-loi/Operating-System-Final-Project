#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "liveview.h"
#include "platform.h"
#include "util.h"

/* ANSI colors used to tell processes apart in the live view. */
static const char *const COLORS[] = {"36", "35", "32", "33", "34", "31"};

/* True when stdout is an interactive terminal. */
static bool active;

void liveview_init(void)
{
    active = stdout_is_tty();
    if (active)
        prepare_console();
}

bool liveview_is_active(void)
{
    return active;
}

void liveview_clear(void)
{
    if (active)
        fputs("\033[H\033[J", stdout);
}

static void print_colored(int pid_index, const char *text)
{
    if (!active) {
        fputs(text, stdout);
        return;
    }
    printf("\033[%sm%s\033[0m", COLORS[pid_index % 6], text);
}

/* Render one round as the single-line entry shown under "Last rounds". */
static void format_round_log(const Round *round, bool dynamic, char *line, size_t size)
{
    char q_buf[32];
    char usage_buf[32];
    char util_buf[32];
    char newq_buf[32];
    int written;

    written = snprintf(line, size, "  R%d %s q=%s used=%s ",
                       round->round, round->id,
                       fmt(round->quantum, q_buf, sizeof(q_buf)),
                       fmt(round->usage, usage_buf, sizeof(usage_buf)));
    if (written < 0)
        written = 0;
    if ((size_t)written < size && dynamic) {
        written += snprintf(line + written, size - (size_t)written,
                            "util=%s%% \xE2\x86\x92 q'=%s ",
                            fmt(round->util, util_buf, sizeof(util_buf)),
                            fmt(round->new_quantum, newq_buf, sizeof(newq_buf)));
        if (written < 0)
            written = 0;
    }
    if ((size_t)written < size) {
        snprintf(line + written, size - (size_t)written, "%s", round->status);
    }
}

static void draw_frame(const Sim *sim, int run, double start, double usage)
{
    char buf_a[64];
    char buf_b[64];

    printf("\033[H\033[J== %s ==  t = %s ms   quantum = %s ms\n\n",
           sim->name,
           fmt(sim->time, buf_a, sizeof(buf_a)),
           fmt(sim->quantum, buf_b, sizeof(buf_b)));

    fputs("CPU     : ", stdout);
    if (run >= 0) {
        double fraction = fmin(1.0, (sim->time - start) / usage);
        int blocks = (int)(fraction * 20.0);

        if (blocks < 0)
            blocks = 0;
        if (blocks > 20)
            blocks = 20;
        print_colored(run, sim->procs[run].id);
        fputs(" [", stdout);
        for (int i = 0; i < blocks; ++i)
            fputs("\xE2\x96\x88", stdout); /* full block */
        for (int i = blocks; i < 20; ++i)
            fputs("\xE2\x96\x91", stdout); /* light shade */
        printf("] %s/%s ms",
               fmt(sim->time - start, buf_a, sizeof(buf_a)),
               fmt(usage, buf_b, sizeof(buf_b)));
    } else {
        fputs("idle", stdout);
    }
    putchar('\n');

    fputs("Ready Q : ", stdout);
    if (sim->queue_count == 0) {
        fputs("(empty)", stdout);
    } else {
        for (int i = 0; i < sim->queue_count; ++i) {
            if (i)
                fputs(" \xE2\x86\x92 ", stdout); /* right arrow */
            print_colored(sim->queue[i], sim->procs[sim->queue[i]].id);
        }
    }
    putchar('\n');

    fputs("I/O     : ", stdout);
    if (sim->wait_count == 0) {
        fputs("-", stdout);
    } else {
        WaitEntry *sorted = xmalloc(sizeof(WaitEntry) * (size_t)sim->wait_count);

        memcpy(sorted, sim->wait, sizeof(WaitEntry) * (size_t)sim->wait_count);
        qsort(sorted, (size_t)sim->wait_count, sizeof(WaitEntry), wait_entry_compare);
        for (int i = 0; i < sim->wait_count; ++i) {
            if (i)
                fputs(", ", stdout);
            print_colored(sorted[i].pid, sorted[i].id);
            printf(" (back t=%s, remaining %s)",
                   fmt(sorted[i].due, buf_a, sizeof(buf_a)),
                   fmt(sorted[i].due - sim->time, buf_b, sizeof(buf_b)));
        }
        free(sorted);
    }
    putchar('\n');

    fputs("Gantt   : ", stdout);
    {
        int first = sim->round_count > 8 ? sim->round_count - 8 : 0;

        for (int i = first; i < sim->round_count; ++i) {
            const Round *round = &sim->rounds[i];
            char segment[64];

            if (i > first)
                fputs("  ", stdout);
            snprintf(segment, sizeof(segment), "%s[%s-%s]",
                     round->id,
                     fmt(round->start, buf_a, sizeof(buf_a)),
                     fmt(round->end, buf_b, sizeof(buf_b)));
            print_colored(round->pid, segment);
        }
    }
    putchar('\n');

    fputs("\nLast rounds:\n", stdout);
    {
        int first = sim->round_count > 6 ? sim->round_count - 6 : 0;

        for (int i = first; i < sim->round_count; ++i) {
            char line[256];

            format_round_log(&sim->rounds[i], sim->dynamic, line, sizeof(line));
            puts(line);
        }
    }
    fflush(stdout);
}

void liveview_draw(const Sim *sim, int run, double start, double usage, void *ctx)
{
    (void)ctx;
    draw_frame(sim, run, start, usage);
}
