#ifndef LIVEVIEW_H
#define LIVEVIEW_H

#include <stdbool.h>

#include "scheduler.h"

/* Enable live rendering when stdout is an interactive terminal. */
void liveview_init(void);

/* True when live rendering is active (stdout is a TTY). */
bool liveview_is_active(void);

/* SimConfig.view callback: draw one animation frame. */
void liveview_draw(const Sim *sim, int run, double start, double usage, void *ctx);

/* Clear the animated screen before the final reports are printed. */
void liveview_clear(void);

#endif
