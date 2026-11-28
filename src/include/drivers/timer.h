#ifndef TIMER_H
#define TIMER_H

#include <stdint.h>

void timer_init(uint32_t frequency_hz);
uint32_t timer_get_ticks(void);
uint32_t timer_get_frequency(void);
uint32_t timer_get_uptime_ms(void);
void timer_sleep_ticks(uint32_t ticks);
void timer_sleep_ms(uint32_t ms);

#endif
