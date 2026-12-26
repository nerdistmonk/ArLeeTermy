/* The screen a window is on: its color depths and resolutions. */

#pragma once

#include <Quickdraw.h>
#include <Windows.h>

#include <stddef.h>

#define SCREEN_CHOICES 24 // no monitor offers more that fit in a list

// a depth or a resolution that the screen can be switched to
struct screen_choice
{
	char name[24];
	int current;

	// a depth
	short depth, color;

	// a resolution, and the depth to go with it
	unsigned long width, height, mode, depth_mode;
};

/* The screen holding most of the window. */
GDHandle screen_of(WindowPtr w);

/* Lists what the screen offers into choices; returns how many. */
int screen_depths(GDHandle screen, struct screen_choice* choices);

/* 0 if there is no Display Manager to change resolutions with. */
int screen_has_display_manager(void);
int screen_resolutions(GDHandle screen, struct screen_choice* choices);

/* Fills in what to go back to after trying another resolution. */
int screen_current_resolution(GDHandle screen, struct screen_choice* now);

OSErr screen_set_depth(GDHandle screen, const struct screen_choice* choice);
OSErr screen_set_resolution(GDHandle screen, const struct screen_choice* choice);
