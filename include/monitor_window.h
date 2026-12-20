#ifndef MONITOR_WINDOW_H
#define MONITOR_WINDOW_H

#include "machine.h"
#include "monitor.h"

/* Open the monitor beside the video window. Call after video_init. */
bool monitor_window_open (Monitor *monitor, const Machine *machine);
/* Safe to call when it is not open. */
void monitor_window_close (void);

#endif /* MONITOR_WINDOW_H */
