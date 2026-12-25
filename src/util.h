#ifndef UTIL_H
#define UTIL_H

#include <stddef.h>

/* Print an error message to stderr and exit with a failure status. */
void die(const char *fmt, ...);

/* Allocation wrappers that abort the program when memory runs out. */
void *xmalloc(size_t size);
void *xrealloc(void *ptr, size_t size);
char *xstrdup(const char *text);

/* Round like Python's round(value, digits). */
double round_digits(double value, int digits);
double rnd(double value);
double round2(double value);

/*
 * Neumaier compensated summation. Python 3.12 uses the same algorithm for
 * sum(), so averages come out bit-for-bit identical.
 */
typedef struct {
    double value;
    double correction;
} FloatSum;

void sum_add(FloatSum *sum, double value);
double sum_value(const FloatSum *sum);

/* Format a number with at most two decimals, dropping trailing zeros. */
const char *fmt(double value, char *buf, size_t size);

#endif
