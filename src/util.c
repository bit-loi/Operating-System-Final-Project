#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "util.h"

void die(const char *fmt, ...)
{
    va_list ap;

    fputs("Error: ", stderr);
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
    exit(EXIT_FAILURE);
}

void *xmalloc(size_t size)
{
    void *ptr = malloc(size ? size : 1);

    if (!ptr)
        die("out of memory.");
    return ptr;
}

void *xrealloc(void *ptr, size_t size)
{
    void *out = realloc(ptr, size ? size : 1);

    if (!out)
        die("out of memory.");
    return out;
}

char *xstrdup(const char *text)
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
double round_digits(double value, int digits)
{
    char buffer[512];

    snprintf(buffer, sizeof(buffer), "%.*f", digits, value);
    return strtod(buffer, NULL);
}

double rnd(double value)
{
    return round_digits(value, 6);
}

double round2(double value)
{
    return round_digits(value, 2);
}

void sum_add(FloatSum *sum, double value)
{
    double total = sum->value + value;

    if (fabs(sum->value) >= fabs(value))
        sum->correction += (sum->value - total) + value;
    else
        sum->correction += (value - total) + sum->value;
    sum->value = total;
}

double sum_value(const FloatSum *sum)
{
    return sum->value + sum->correction;
}

const char *fmt(double value, char *buf, size_t size)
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
