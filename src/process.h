#ifndef PROCESS_H
#define PROCESS_H

/* A parsed comma-separated list of positive numbers. */
typedef struct {
    double *values;
    int count;
} List;

/* Immutable process description: CPU bursts with I/O bursts in between. */
typedef struct {
    char id[16];
    double *cpu; /* CPU burst lengths */
    int ncpu;
    double *io;  /* I/O burst lengths, ncpu - 1 entries */
    int nio;
} Proc;

/*
 * Parse a comma separated list of positive numbers. An empty value (or "-")
 * means "no entries".
 */
List parse_list(const char *text, const char *label);

/* Parse a process spec such as "P2=40,30/80" (ID defaults to P<index+1>). */
Proc parse_proc(const char *spec, int index);

/* Parse a floating point command line option value. */
double parse_number(const char *text, const char *option);

void list_free(List *list);
void proc_free(Proc *proc);

#endif
