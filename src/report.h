#ifndef REPORT_H
#define REPORT_H

#include "scheduler.h"

/* Print the per-round table, per-process metrics and averages for one run. */
void report_result(const Result *result);

/* Print the Dynamic RR vs Traditional RR metric comparison. */
void report_comparison(const Result *dynamic, const Result *traditional);

#endif
