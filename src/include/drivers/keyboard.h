#ifndef KEYBOARD_H
#define KEYBOARD_H

#include <stdbool.h>

void keyboard_init(void);
bool keyboard_has_char(void);
char keyboard_getchar(void);
void keyboard_reboot(void);

#endif
