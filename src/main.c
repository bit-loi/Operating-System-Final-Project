#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "liveview.h"
#include "process.h"
#include "report.h"
#include "scheduler.h"
#include "util.h"

#define NUM_ELEMENTS(array) ((int)(sizeof(array) / sizeof((array)[0])))

static const char *const DEFAULT_UTILS = "30,60,90,30,60,90,30";
static const char *const DEFAULT_SPECS[] = {
    "P1=200", "P2=40,30/80", "P3=100,50/50"
};

typedef struct {
    double quantum;
    double speed;
    const char *utils_arg;
    const char **specs;
    int spec_count;
    int spec_capacity;
} Options;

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

static void add_proc_spec(Options *options, const char *value)
{
    if (options->spec_count == options->spec_capacity) {
        options->spec_capacity = options->spec_capacity ? options->spec_capacity * 2 : 4;
        options->specs = xrealloc(options->specs,
                                  sizeof(char *) * (size_t)options->spec_capacity);
    }
    options->specs[options->spec_count++] = value;
}

static Options parse_options(int argc, char **argv)
{
    Options options = {0};

    options.quantum = 100.0;
    options.speed = 100.0;
    options.utils_arg = DEFAULT_UTILS;

    for (int i = 1; i < argc; ++i) {
        char *arg = argv[i];
        char *equals;
        const char *value = NULL;

        if (strcmp(arg, "-h") == 0 || strcmp(arg, "--help") == 0) {
            print_usage(stdout);
            exit(EXIT_SUCCESS);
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

        if (strcmp(arg, "--quantum") == 0)
            options.quantum = parse_number(value, "--quantum");
        else if (strcmp(arg, "--speed") == 0)
            options.speed = parse_number(value, "--speed");
        else if (strcmp(arg, "--utils") == 0)
            options.utils_arg = value;
        else
            add_proc_spec(&options, value);
    }
    return options;
}

int main(int argc, char **argv)
{
    Options options = parse_options(argc, argv);
    List utils;
    const char *const *specs;
    int spec_count;
    Proc *procs;
    Result dynamic;
    Result traditional;
    SimConfig config;

    if (options.quantum <= 0.0)
        die("quantum must be greater than 0.");

    utils = parse_list(options.utils_arg, "utilization");
    if (utils.count == 0)
        die("utilization must be between 1 and 100.");
    for (int i = 0; i < utils.count; ++i) {
        if (utils.values[i] > 100.0)
            die("utilization must be between 1 and 100.");
    }

    if (options.spec_count == 0) {
        specs = DEFAULT_SPECS;
        spec_count = NUM_ELEMENTS(DEFAULT_SPECS);
    } else {
        specs = (const char *const *)options.specs;
        spec_count = options.spec_count;
    }

    procs = xmalloc(sizeof(Proc) * (size_t)spec_count);
    for (int i = 0; i < spec_count; ++i)
        procs[i] = parse_proc(specs[i], i);

    liveview_init();

    config.quantum = options.quantum;
    config.utils = utils.values;
    config.utils_count = utils.count;
    config.speed = options.speed;
    config.view = (liveview_is_active() && options.speed > 0.0) ? liveview_draw : NULL;
    config.view_ctx = NULL;

    dynamic = simulate("Dynamic RR", true, procs, spec_count, &config);
    traditional = simulate("Traditional RR", false, procs, spec_count, &config);

    if (options.speed > 0.0)
        liveview_clear();

    report_result(&dynamic);
    report_result(&traditional);
    report_comparison(&dynamic, &traditional);

    result_free(&dynamic);
    result_free(&traditional);
    for (int i = 0; i < spec_count; ++i)
        proc_free(&procs[i]);
    free(procs);
    list_free(&utils);
    free(options.specs);
    return 0;
}
