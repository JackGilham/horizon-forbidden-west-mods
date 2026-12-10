#pragma once
#include <stdbool.h>
#include <stdint.h>

bool wheel_sound_matches(unsigned char *image, uintptr_t relocated_base);
bool wheel_sound_prepare(unsigned char *image);
bool wheel_sound_queue(void);
void wheel_sound_remove(void);

/* Only the weapon wheel uses this entry point. All gameplay changes are native. */
void wheel_sound_request(unsigned char *combat, unsigned char *reward);
