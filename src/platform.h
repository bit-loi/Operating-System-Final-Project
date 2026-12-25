#ifndef PLATFORM_H
#define PLATFORM_H

#include <stdbool.h>

/* OS-specific helpers isolated behind a small interface. */
void sleep_seconds(double seconds);
void prepare_console(void);
bool stdout_is_tty(void);

#endif
