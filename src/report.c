#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "report.h"
#include "util.h"

#define MAX_COLS 10
#define CELL_SIZE 64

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

static void report_rounds(const Result *result)
{
    char a[32];
    char b[32];
    char c[32];
    char d[32];
    char e[32];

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
}

static void report_processes(const Result *result)
{
    static const char *const headers[] = {"Proc", "CT", "TAT", "CPU", "I/O", "WT"};
    int columns = 6;
    char *cells = xmalloc((size_t)result->per_count * (size_t)columns * CELL_SIZE);
    char a[32];
    char b[32];
    char c[32];
    char d[32];
    char e[32];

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

void report_result(const Result *result)
{
    char a[32];
    char b[32];
    char c[32];
    char d[32];
    char e[32];

    printf("\n=== %s ===\n", result->name);
    report_rounds(result);
    putchar('\n');
    report_processes(result);

    printf("\nAvg WT = %s | Avg TAT = %s | Avg CT = %s | Total CT = %s | Total CPU = %s\n",
           fmt(result->avg_wt, a, sizeof(a)),
           fmt(result->avg_tat, b, sizeof(b)),
           fmt(result->avg_ct, c, sizeof(c)),
           fmt(result->total_ct, d, sizeof(d)),
           fmt(result->total_cpu, e, sizeof(e)));
}

void report_comparison(const Result *dynamic, const Result *traditional)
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
