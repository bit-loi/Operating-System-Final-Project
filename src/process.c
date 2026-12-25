#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "process.h"
#include "util.h"

List parse_list(const char *text, const char *label)
{
    List list = {NULL, 0};
    char *buffer;
    char *start;
    char *write;
    char *read;
    int capacity = 0;

    buffer = xstrdup(text);

    /* Drop every whitespace character so "10, 20" and "10,20" are equal. */
    write = buffer;
    for (read = buffer; *read; ++read) {
        if (!isspace((unsigned char)*read))
            *write++ = *read;
    }
    *write = '\0';

    if (*buffer == '\0' || strcmp(buffer, "-") == 0) {
        free(buffer);
        return list;
    }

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

Proc parse_proc(const char *spec, int index)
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
    free(buffer);
    return proc;
}

double parse_number(const char *text, const char *option)
{
    char *end;
    double value = strtod(text, &end);

    if (end == text || *end != '\0')
        die("argument %s: invalid float value: '%s'", option, text);
    return value;
}

void list_free(List *list)
{
    free(list->values);
    list->values = NULL;
    list->count = 0;
}

void proc_free(Proc *proc)
{
    free(proc->cpu);
    free(proc->io);
    proc->cpu = NULL;
    proc->io = NULL;
    proc->ncpu = 0;
    proc->nio = 0;
}
