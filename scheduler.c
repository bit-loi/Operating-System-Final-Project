/*
 * scheduler.c - Traditional vs Dynamic Round Robin CPU scheduling simulator.
 *
 * This is a C11 port of the original Python simulator. It runs the same batch
 * of processes through two schedulers:
 *
 *   - Traditional Round Robin: the time quantum never changes.
 *   - Dynamic Round Robin: after every round the quantum is adjusted based on
 *     the reported CPU utilization (see adjust_quantum below).
 *
 * Build:
 *   cc -std=c11 -O2 -Wall -Wextra -o scheduler scheduler.c -lm
 */

#define _POSIX_C_SOURCE 200809L

#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <io.h>
#include <windows.h>
#else
#include <time.h>
#include <unistd.h>
#endif

#define EPS 1e-6
#define MAX_ROUNDS 5000
#define FPS 20
#define MAX_COLS 10
#define CELL_SIZE 64

/* ANSI colors used to tell processes apart in the live view. */
static const char *const COLORS[] = {"36", "35", "32", "33", "34", "31"};

/* True when stdout is an interactive terminal. */
static bool live;

/* ---------------------------------------------------------------- helpers */

static void die(const char *fmt, ...)
{
    va_list ap;

    fputs("Error: ", stderr);
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
    exit(EXIT_FAILURE);
}

static void *xmalloc(size_t size)
{
    void *ptr = malloc(size ? size : 1);

    if (!ptr)
        die("out of memory.");
    return ptr;
}

static void *xrealloc(void *ptr, size_t size)
{
    void *out = realloc(ptr, size ? size : 1);

    if (!out)
        die("out of memory.");
    return out;
}

static char *xstrdup(const char *text)
{
    size_t len = strlen(text) + 1;
    char *copy = xmalloc(len);

    memcpy(copy, text, len);
    return copy;
}

/*
 * Round like Python's round(value, digits). Formatting to the requested
 * number of decimals (half-way values go to the even neighbour) and parsing
 * the text back gives the same double as Python's decimal rounding.
 */
static double round_digits(double value, int digits)
{
    char buffer[512];

    snprintf(buffer, sizeof(buffer), "%.*f", digits, value);
    return strtod(buffer, NULL);
}

static double rnd(double value)
{
    return round_digits(value, 6);
}

static double round2(double value)
{
    return round_digits(value, 2);
}

/*
 * Neumaier compensated summation. Python 3.12 uses the same algorithm for
 * sum(), so averages come out bit-for-bit identical.
 */
typedef struct {
    double value;
    double correction;
} FloatSum;

static void sum_add(FloatSum *sum, double value)
{
    double total = sum->value + value;

    if (fabs(sum->value) >= fabs(value))
        sum->correction += (sum->value - total) + value;
    else
        sum->correction += (value - total) + sum->value;
    sum->value = total;
}

static double sum_value(const FloatSum *sum)
{
    return sum->value + sum->correction;
}

/* Format a number with at most two decimals, dropping trailing zeros. */
static const char *fmt(double value, char *buf, size_t size)
{
    char *dot;
    char *end;

    snprintf(buf, size, "%.2f", value);
    dot = strchr(buf, '.');
    if (!dot)
        return buf;

    end = buf + strlen(buf) - 1;
    while (end > dot && *end == '0')
        --end;
    if (end == dot)
        --end;
    end[1] = '\0';
    return buf;
}

static void sleep_seconds(double seconds)
{
#ifdef _WIN32
    if (seconds <= 0.0)
        return;
    Sleep((DWORD)(seconds * 1000.0 + 0.5));
#else
    struct timespec ts;

    if (seconds <= 0.0)
        return;
    ts.tv_sec = (time_t)seconds;
    ts.tv_nsec = (long)((seconds - (double)ts.tv_sec) * 1e9);
    nanosleep(&ts, NULL);
#endif
}

static void prepare_console(void)
{
#ifdef _WIN32
    HANDLE handle = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode;

    SetConsoleOutputCP(CP_UTF8);
    if (GetConsoleMode(handle, &mode))
        SetConsoleMode(handle, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
#endif
}

static bool stdout_is_tty(void)
{
#ifdef _WIN32
    return _isatty(_fileno(stdout)) != 0;
#else
    return isatty(fileno(stdout)) != 0;
#endif
}

static void print_colored(int pid_index, const char *text)
{
    if (!live) {
        fputs(text, stdout);
        return;
    }
    printf("\033[%sm%s\033[0m", COLORS[pid_index % 6], text);
}

/* ---------------------------------------------------------------- parsing */

typedef struct {
    double *values;
    int count;
} List;

static char *trim(char *text)
{
    char *end;

    while (*text && isspace((unsigned char)*text))
        ++text;
    end = text + strlen(text);
    while (end > text && isspace((unsigned char)end[-1]))
        *--end = '\0';
    return text;
}

/*
 * Parse a comma separated list of positive numbers. An empty value (or "-")
 * means "no entries".
 */
static List parse_list(char *text, const char *label)
{
    List list = {NULL, 0};
    char *buffer;
    char *start;
    char *write;
    char *read;
    int capacity = 0;

    text = trim(text);
    if (*text == '\0' || strcmp(text, "-") == 0)
        return list;

    buffer = xstrdup(text);
    write = buffer;
    for (read = buffer; *read; ++read) {
        if (!isspace((unsigned char)*read))
            *write++ = *read;
    }
    *write = '\0';

    start = buffer;
    for (;;) {
        char *comma = strchr(start, ',');
        char *end;
        double value;

        if (comma)
            *comma = '\0';
        value = strtod(start, &end);
        if (end == start || *end != '\0')
            die("%s must be numeric.", label);
        if (value <= 0.0)
            die("%s must be greater than 0.", label);

        if (list.count == capacity) {
            capacity = capacity ? capacity * 2 : 4;
            list.values = xrealloc(list.values, sizeof(double) * (size_t)capacity);
        }
        list.values[list.count++] = value;

        if (!comma)
            break;
        start = comma + 1;
    }
    free(buffer);
    return list;
}

typedef struct {
    char id[16];
    double *cpu; /* CPU burst lengths */
    int ncpu;
    double *io; /* I/O burst lengths, ncpu - 1 entries */
    int nio;
    int stage; /* index of the current CPU burst */
    double rem; /* remaining time of the current CPU burst */
    double ct;  /* completion time */
} Proc;

static Proc parse_proc(const char *spec, int index)
{
    Proc proc;
    const char *body;
    const char *equals = strchr(spec, '=');
    char *buffer;
    char *slash;
    char *io_text = NULL;
    char cpu_label[64];
    char io_label[64];
    List cpu;
    List io = {NULL, 0};

    memset(&proc, 0, sizeof(proc));
    snprintf(proc.id, sizeof(proc.id), "P%d", index + 1);

    body = equals ? equals + 1 : spec;
    buffer = xstrdup(body);
    slash = strchr(buffer, '/');
    if (slash) {
        *slash = '\0';
        io_text = slash + 1;
    }

    snprintf(cpu_label, sizeof(cpu_label), "%s CPU burst", proc.id);
    snprintf(io_label, sizeof(io_label), "%s I/O burst", proc.id);
    cpu = parse_list(buffer, cpu_label);
    if (io_text)
        io = parse_list(io_text, io_label);

    if (cpu.count == 0)
        die("%s needs at least one CPU burst.", proc.id);
    if (io.count != cpu.count - 1)
        die("%s has %d CPU burst(s), so it needs %d I/O burst(s) (found %d).",
            proc.id, cpu.count, cpu.count - 1, io.count);

    proc.cpu = cpu.values;
    proc.ncpu = cpu.count;
    proc.io = io.values;
    proc.nio = io.count;
    proc.rem = proc.cpu[0];
    free(buffer);
    return proc;
}

static double parse_number(const char *text, const char *option)
{
    char *end;
    double value = strtod(text, &end);

    if (end == text || *end != '\0')
        die("argument %s: invalid float value: '%s'", option, text);
    return value;
}

/* ---------------------------------------------------------------- engine */

typedef struct {
    double due;
    int pid;
    const char *id;
} WaitEntry;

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

typedef struct {
    const char *name;
    bool dynamic;
    double quantum;
    const double *utils;
    int utils_count;
    double speed;
    Proc *procs;
    int proc_count;
    int *queue;
    int queue_count;
    WaitEntry *wait;
    int wait_count;
    double time;
    Round *rounds;
    int round_count;
    int round_capacity;
    char **log;
    int log_count;
    int log_capacity;
} Sim;

typedef struct {
    char id[16];
    double ct;
    double tat;
    double cpu;
    double io;
    double wt;
} PerProc;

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

static int wait_compare(const void *left, const void *right)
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

    qsort(sim->wait, (size_t)sim->wait_count, sizeof(WaitEntry), wait_compare);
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

static void log_push(Sim *sim, const char *line)
{
    if (sim->log_count == sim->log_capacity) {
        sim->log_capacity *= 2;
        sim->log = xrealloc(sim->log, sizeof(char *) * (size_t)sim->log_capacity);
    }
    sim->log[sim->log_count++] = xstrdup(line);
}

static void sim_draw(Sim *sim, int run, double start, double usage)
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
        qsort(sorted, (size_t)sim->wait_count, sizeof(WaitEntry), wait_compare);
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
        int first = sim->log_count > 6 ? sim->log_count - 6 : 0;

        for (int i = first; i < sim->log_count; ++i)
            puts(sim->log[i]);
    }
    fflush(stdout);
}

static void sim_advance(Sim *sim, double target, int run, double start, double usage)
{
    if (live && sim->speed > 0.0) {
        double step = sim->speed / FPS;

        while (sim->time < target - EPS) {
            double next = fmin(target, sim->time + step);

            sleep_seconds((next - sim->time) / sim->speed);
            sim->time = next;
            sim_wake(sim);
            sim_draw(sim, run, start, usage);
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
        Proc *proc = &sim->procs[i];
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

static void sim_run(Sim *sim)
{
    while (sim->queue_count > 0 || sim->wait_count > 0) {
        int pid;
        Proc *proc;
        double usage;
        double start;
        const char *status;
        Round round;
        char q_buf[32];
        char usage_buf[32];
        char util_buf[32];
        char newq_buf[32];
        char line[256];
        int written;

        if (sim->queue_count == 0) {
            double earliest = sim->wait[0].due;

            for (int i = 1; i < sim->wait_count; ++i) {
                if (sim->wait[i].due < earliest)
                    earliest = sim->wait[i].due;
            }
            sim_advance(sim, earliest, -1, 0.0, 1.0);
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

        if (proc->rem <= EPS) {
            if (proc->stage == proc->ncpu - 1) {
                proc->ct = sim->time;
                status = "Completed";
            } else {
                wait_push(sim, rnd(sim->time + proc->io[proc->stage]), pid);
                ++proc->stage;
                proc->rem = proc->cpu[proc->stage];
                status = "Moved to I/O";
            }
        } else {
            queue_push(sim, pid);
            status = "Preempted";
        }

        memset(&round, 0, sizeof(round));
        round.round = sim->round_count + 1;
        round.pid = pid;
        snprintf(round.id, sizeof(round.id), "%s", proc->id);
        round.quantum = sim->quantum;
        round.usage = usage;
        round.start = start;
        round.end = sim->time;
        round.remaining = strcmp(status, "Preempted") == 0 ? proc->rem : 0.0;
        round.status = status;

        if (sim->dynamic) {
            /* The new quantum applies to the next round. */
            double util = sim->utils[(round.round - 1) % sim->utils_count];

            round.util = util;
            round.adjustment = util < 40.0 ? "Increase q"
                              : util <= 80.0 ? "Acceptable"
                                             : "Decrease q";
            sim->quantum = rnd(sim->quantum * (util < 40.0 ? 1.2
                                             : util <= 80.0 ? 1.0
                                                            : 0.8));
            round.new_quantum = sim->quantum;
        }
        rounds_push(sim, &round);

        written = snprintf(line, sizeof(line), "  R%d %s q=%s used=%s ",
                           round.round, proc->id,
                           fmt(round.quantum, q_buf, sizeof(q_buf)),
                           fmt(usage, usage_buf, sizeof(usage_buf)));
        if (written < 0)
            written = 0;
        if ((size_t)written < sizeof(line) && sim->dynamic) {
            written += snprintf(line + written, sizeof(line) - (size_t)written,
                                "util=%s%% \xE2\x86\x92 q'=%s ",
                                fmt(round.util, util_buf, sizeof(util_buf)),
                                fmt(round.new_quantum, newq_buf, sizeof(newq_buf)));
            if (written < 0)
                written = 0;
        }
        if ((size_t)written < sizeof(line)) {
            snprintf(line + written, sizeof(line) - (size_t)written, "%s", status);
        }
        log_push(sim, line);

        if (live && sim->speed > 0.0)
            sim_draw(sim, -1, 0.0, 1.0);
    }
}

/* --------------------------------------------------------------- reports */

static char *cell_at(char *cells, int columns, int row, int column)
{
    return cells + ((size_t)row * (size_t)columns + (size_t)column) * CELL_SIZE;
}

static void print_table(int columns, const char *const *headers, int rows,
                        const char *cells)
{
    int widths[MAX_COLS] = {0};

    for (int column = 0; column < columns; ++column)
        widths[column] = (int)strlen(headers[column]);
    for (int row = 0; row < rows; ++row) {
        for (int column = 0; column < columns; ++column) {
            int width = (int)strlen(cell_at((char *)cells, columns, row, column));

            if (width > widths[column])
                widths[column] = width;
        }
    }

    for (int column = 0; column < columns; ++column) {
        if (column)
            fputs(" | ", stdout);
        printf("%-*s", widths[column], headers[column]);
    }
    putchar('\n');

    for (int column = 0; column < columns; ++column) {
        if (column)
            fputs("-+-", stdout);
        for (int i = 0; i < widths[column]; ++i)
            putchar('-');
    }
    putchar('\n');

    for (int row = 0; row < rows; ++row) {
        for (int column = 0; column < columns; ++column) {
            if (column)
                fputs(" | ", stdout);
            printf("%-*s", widths[column], cell_at((char *)cells, columns, row, column));
        }
        putchar('\n');
    }
}

static void report(const Result *result)
{
    char a[32];
    char b[32];
    char c[32];
    char d[32];
    char e[32];

    printf("\n=== %s ===\n", result->name);

    if (result->dynamic) {
        static const char *const headers[] = {
            "Round", "Proc", "PrevQ", "Usage", "Util%",
            "Adjustment", "NewQ", "Rem", "Start", "Finish"
        };
        int columns = 10;
        char *cells = xmalloc((size_t)result->round_count * (size_t)columns * CELL_SIZE);

        for (int i = 0; i < result->round_count; ++i) {
            const Round *round = &result->rounds[i];

            snprintf(cell_at(cells, columns, i, 0), CELL_SIZE, "%d", round->round);
            snprintf(cell_at(cells, columns, i, 1), CELL_SIZE, "%s", round->id);
            snprintf(cell_at(cells, columns, i, 2), CELL_SIZE, "%s",
                     fmt(round->quantum, a, sizeof(a)));
            snprintf(cell_at(cells, columns, i, 3), CELL_SIZE, "%s",
                     fmt(round->usage, b, sizeof(b)));
            snprintf(cell_at(cells, columns, i, 4), CELL_SIZE, "%s",
                     fmt(round->util, c, sizeof(c)));
            snprintf(cell_at(cells, columns, i, 5), CELL_SIZE, "%s",
                     round->adjustment);
            snprintf(cell_at(cells, columns, i, 6), CELL_SIZE, "%s",
                     fmt(round->new_quantum, d, sizeof(d)));
            snprintf(cell_at(cells, columns, i, 7), CELL_SIZE, "%s",
                     fmt(round->remaining, e, sizeof(e)));
            snprintf(cell_at(cells, columns, i, 8), CELL_SIZE, "%s",
                     fmt(round->start, a, sizeof(a)));
            snprintf(cell_at(cells, columns, i, 9), CELL_SIZE, "%s",
                     fmt(round->end, b, sizeof(b)));
        }
        print_table(columns, headers, result->round_count, cells);
        free(cells);
    } else {
        static const char *const headers[] = {
            "Round", "Proc", "Quantum", "Usage", "Rem",
            "Start", "Finish", "Status"
        };
        int columns = 8;
        char *cells = xmalloc((size_t)result->round_count * (size_t)columns * CELL_SIZE);

        for (int i = 0; i < result->round_count; ++i) {
            const Round *round = &result->rounds[i];

            snprintf(cell_at(cells, columns, i, 0), CELL_SIZE, "%d", round->round);
            snprintf(cell_at(cells, columns, i, 1), CELL_SIZE, "%s", round->id);
            snprintf(cell_at(cells, columns, i, 2), CELL_SIZE, "%s",
                     fmt(round->quantum, a, sizeof(a)));
            snprintf(cell_at(cells, columns, i, 3), CELL_SIZE, "%s",
                     fmt(round->usage, b, sizeof(b)));
            snprintf(cell_at(cells, columns, i, 4), CELL_SIZE, "%s",
                     fmt(round->remaining, c, sizeof(c)));
            snprintf(cell_at(cells, columns, i, 5), CELL_SIZE, "%s",
                     fmt(round->start, d, sizeof(d)));
            snprintf(cell_at(cells, columns, i, 6), CELL_SIZE, "%s",
                     fmt(round->end, e, sizeof(e)));
            snprintf(cell_at(cells, columns, i, 7), CELL_SIZE, "%s",
                     round->status);
        }
        print_table(columns, headers, result->round_count, cells);
        free(cells);
    }

    putchar('\n');

    {
        static const char *const headers[] = {"Proc", "CT", "TAT", "CPU", "I/O", "WT"};
        int columns = 6;
        char *cells = xmalloc((size_t)result->per_count * (size_t)columns * CELL_SIZE);

        for (int i = 0; i < result->per_count; ++i) {
            const PerProc *entry = &result->per[i];

            snprintf(cell_at(cells, columns, i, 0), CELL_SIZE, "%s", entry->id);
            snprintf(cell_at(cells, columns, i, 1), CELL_SIZE, "%s",
                     fmt(entry->ct, a, sizeof(a)));
            snprintf(cell_at(cells, columns, i, 2), CELL_SIZE, "%s",
                     fmt(entry->tat, b, sizeof(b)));
            snprintf(cell_at(cells, columns, i, 3), CELL_SIZE, "%s",
                     fmt(entry->cpu, c, sizeof(c)));
            snprintf(cell_at(cells, columns, i, 4), CELL_SIZE, "%s",
                     fmt(entry->io, d, sizeof(d)));
            snprintf(cell_at(cells, columns, i, 5), CELL_SIZE, "%s",
                     fmt(entry->wt, e, sizeof(e)));
        }
        print_table(columns, headers, result->per_count, cells);
        free(cells);
    }

    printf("\nAvg WT = %s | Avg TAT = %s | Avg CT = %s | Total CT = %s | Total CPU = %s\n",
           fmt(result->avg_wt, a, sizeof(a)),
           fmt(result->avg_tat, b, sizeof(b)),
           fmt(result->avg_ct, c, sizeof(c)),
           fmt(result->total_ct, d, sizeof(d)),
           fmt(result->total_cpu, e, sizeof(e)));
}

static void compare(const Result *dynamic, const Result *traditional)
{
    static const char *const headers[] = {"Metric", "Dynamic RR", "Traditional RR", "Better"};
    char cells[4 * 4 * CELL_SIZE];
    char a[32];
    char b[32];
    struct {
        const char *label;
        double dynamic;
        double traditional;
    } rows[] = {
        {"Avg waiting time", dynamic->avg_wt, traditional->avg_wt},
        {"Avg turnaround time", dynamic->avg_tat, traditional->avg_tat},
        {"Total completion time", dynamic->total_ct, traditional->total_ct},
        {"Total CPU time", dynamic->total_cpu, traditional->total_cpu},
    };
    int count = (int)(sizeof(rows) / sizeof(rows[0]));
    int columns = 4;

    puts("\n=== Comparison (lower is better) ===");

    for (int i = 0; i < count; ++i) {
        double d = round2(rows[i].dynamic);
        double t = round2(rows[i].traditional);
        const char *better = d == t ? "Tie" : d < t ? "Dynamic RR" : "Traditional RR";

        snprintf(cell_at(cells, columns, i, 0), CELL_SIZE, "%s", rows[i].label);
        snprintf(cell_at(cells, columns, i, 1), CELL_SIZE, "%s", fmt(d, a, sizeof(a)));
        snprintf(cell_at(cells, columns, i, 2), CELL_SIZE, "%s", fmt(t, b, sizeof(b)));
        snprintf(cell_at(cells, columns, i, 3), CELL_SIZE, "%s", better);
    }
    print_table(columns, headers, count, cells);
}

/* ------------------------------------------------------------------ main */

static void print_usage(FILE *out)
{
    fputs(
        "Usage: scheduler [options]\n"
        "\n"
        "Options:\n"
        "  --quantum Q    time quantum in ms (default: 100)\n"
        "  --utils LIST   CPU utilization (%) per round, comma separated\n"
        "                 (default: 30,60,90,30,60,90,30; the list repeats\n"
        "                 cyclically when there are more rounds)\n"
        "  --proc SPEC    process specification, repeatable\n"
        "                 e.g. P1=300 or P2=40,30/80 (CPU bursts / I/O bursts)\n"
        "                 (default: P1=200, P2=40,30/80, P3=100,50/50)\n"
        "  --speed S      simulated ms per real second (default: 100;\n"
        "                 0 disables the animation)\n"
        "  -h, --help     show this help message\n",
        out);
}

static Result simulate(const char *name, Proc *procs, int proc_count, bool dynamic,
                       double quantum, const double *utils, int utils_count,
                       double speed)
{
    Sim sim;
    Result result;

    memset(&sim, 0, sizeof(sim));
    sim.name = name;
    sim.dynamic = dynamic;
    sim.quantum = quantum;
    sim.utils = utils;
    sim.utils_count = utils_count;
    sim.speed = speed;
    sim.proc_count = proc_count;
    sim.procs = xmalloc(sizeof(Proc) * (size_t)proc_count);
    for (int i = 0; i < proc_count; ++i) {
        sim.procs[i] = procs[i];
        sim.procs[i].stage = 0;
        sim.procs[i].rem = sim.procs[i].cpu[0];
        sim.procs[i].ct = 0.0;
    }

    sim.queue = xmalloc(sizeof(int) * (size_t)proc_count);
    sim.wait = xmalloc(sizeof(WaitEntry) * (size_t)proc_count);
    for (int i = 0; i < proc_count; ++i)
        sim.queue[sim.queue_count++] = i;

    sim.round_capacity = 64;
    sim.rounds = xmalloc(sizeof(Round) * (size_t)sim.round_capacity);
    sim.log_capacity = 64;
    sim.log = xmalloc(sizeof(char *) * (size_t)sim.log_capacity);

    sim_run(&sim);
    result = sim_result(&sim);

    free(sim.queue);
    free(sim.wait);
    for (int i = 0; i < sim.log_count; ++i)
        free(sim.log[i]);
    free(sim.log);
    free(sim.procs);
    return result;
}

int main(int argc, char **argv)
{
    double quantum = 100.0;
    double speed = 100.0;
    const char *utils_arg = "30,60,90,30,60,90,30";
    const char **specs = NULL;
    int spec_count = 0;
    int spec_capacity = 0;
    List utils;
    char *utils_copy;
    Proc *procs;
    Result dynamic;
    Result traditional;

    for (int i = 1; i < argc; ++i) {
        char *arg = argv[i];
        char *equals;
        const char *value = NULL;

        if (strcmp(arg, "-h") == 0 || strcmp(arg, "--help") == 0) {
            print_usage(stdout);
            return 0;
        }
        if (strncmp(arg, "--", 2) != 0)
            die("unrecognized argument: %s", arg);

        equals = strchr(arg, '=');
        if (equals) {
            *equals = '\0';
            value = equals + 1;
        }

        if (strcmp(arg, "--quantum") != 0 && strcmp(arg, "--speed") != 0 &&
            strcmp(arg, "--utils") != 0 && strcmp(arg, "--proc") != 0) {
            die("unrecognized argument: %s", arg);
        }
        if (!value) {
            if (i + 1 >= argc)
                die("argument %s: expected one argument", arg);
            value = argv[++i];
        }

        if (strcmp(arg, "--quantum") == 0) {
            quantum = parse_number(value, "--quantum");
        } else if (strcmp(arg, "--speed") == 0) {
            speed = parse_number(value, "--speed");
        } else if (strcmp(arg, "--utils") == 0) {
            utils_arg = value;
        } else {
            if (spec_count == spec_capacity) {
                spec_capacity = spec_capacity ? spec_capacity * 2 : 4;
                specs = xrealloc(specs, sizeof(char *) * (size_t)spec_capacity);
            }
            specs[spec_count++] = value;
        }
    }

    if (quantum <= 0.0)
        die("quantum must be greater than 0.");

    utils_copy = xstrdup(utils_arg);
    utils = parse_list(utils_copy, "utilization");
    free(utils_copy);
    if (utils.count == 0)
        die("utilization must be between 1 and 100.");
    for (int i = 0; i < utils.count; ++i) {
        if (utils.values[i] > 100.0)
            die("utilization must be between 1 and 100.");
    }

    {
        static const char *const defaults[] = {
            "P1=200", "P2=40,30/80", "P3=100,50/50"
        };

        if (spec_count == 0) {
            specs = (const char **)defaults;
            spec_count = (int)(sizeof(defaults) / sizeof(defaults[0]));
        }
    }

    procs = xmalloc(sizeof(Proc) * (size_t)spec_count);
    for (int i = 0; i < spec_count; ++i)
        procs[i] = parse_proc(specs[i], i);

    live = stdout_is_tty();
    if (live)
        prepare_console();

    dynamic = simulate("Dynamic RR", procs, spec_count, true, quantum,
                       utils.values, utils.count, speed);
    traditional = simulate("Traditional RR", procs, spec_count, false, quantum,
                           utils.values, utils.count, speed);

    if (live && speed > 0.0)
        fputs("\033[H\033[J", stdout);

    report(&dynamic);
    report(&traditional);
    compare(&dynamic, &traditional);

    return 0;
}
