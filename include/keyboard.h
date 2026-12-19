#ifndef KEYBOARD_H
#define KEYBOARD_H

#include "config.h"

/* Queue a key press coming from a non-blocking source such as the window. */
void keyboard_push (Byte key);

/* Read keys from the queue instead of blocking on stdin. */
void keyboard_use_queue (void);

#endif /* KEYBOARD_H */
