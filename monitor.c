#include "monitor.h"

#include <Displays.h>
#include <Events.h>
#include <Gestalt.h>
#include <Menus.h>
#include <Palettes.h>
#include <Video.h>

#include <stdio.h>
#include <string.h>

GDHandle screen_of(WindowPtr w)
{
	GrafPtr previous;
	GetPort(&previous);
	SetPort(w);

	Rect area = w->portRect;
	LocalToGlobal((Point*)&area.top);
	LocalToGlobal((Point*)&area.bottom);
	SetPort(previous);

	GDHandle screen = GetMaxDevice(&area);
	return screen != NULL ? screen : GetMainDevice();
}

int screen_depths(GDHandle screen, struct screen_choice* choices)
{
	static const struct { short depth, color; const char* name; } all[] = {
		{ 1, 0, "Black & White" }, { 2, 0, "4 grays" }, { 4, 0, "16 grays" }, { 8, 0, "256 grays" },
		{ 2, 1, "4 colors" }, { 4, 1, "16 colors" }, { 8, 1, "256 colors" },
		{ 16, 1, "Thousands of colors" }, { 32, 1, "Millions of colors" },
	};

	short depth = (**(**screen).gdPMap).pixelSize;
	int color = TestDeviceAttribute(screen, gdDevType);
	int count = 0;

	for (size_t i = 0; i < sizeof(all) / sizeof(all[0]); i++)
	{
		if (!HasDepth(screen, all[i].depth, 1 << gdDevType, (short)(all[i].color << gdDevType))) continue;

		struct screen_choice* c = &choices[count++];
		memset(c, 0, sizeof(*c));
		strcpy(c->name, all[i].name);
		c->depth = all[i].depth;
		c->color = all[i].color;
		c->current = all[i].depth == depth && (depth == 1 || all[i].color == color);
	}
	return count;
}

int screen_has_display_manager(void)
{
	long version;
	// listing a monitor's resolutions came with version 2
	return Gestalt(gestaltDisplayMgrVers, &version) == noErr && version >= 0x0200;
}

int screen_current_resolution(GDHandle screen, struct screen_choice* now)
{
	VDSwitchInfoRec info;
	memset(&info, 0, sizeof(info));
	if (DMGetDisplayMode(screen, &info) != noErr) return 0;

	memset(now, 0, sizeof(*now));
	now->mode = info.csData;
	now->depth_mode = info.csMode;
	now->width = (unsigned long)((**screen).gdRect.right - (**screen).gdRect.left);
	now->height = (unsigned long)((**screen).gdRect.bottom - (**screen).gdRect.top);
	return 1;
}

struct collection
{
	struct screen_choice* choices;
	int count;
	short depth; // the one in use, to be kept if the new size allows
};

// called by the Display Manager for each mode; what it points to doesn't last
static pascal void collect(void* data, DMListIndexType index, DMDisplayModeListEntryPtr entry)
{
	(void)index;
	struct collection* list = data;

	unsigned long flags = entry->displayModeTimingInfo->csTimingFlags;
	if (!(flags & (1L << kModeValid)) || !(flags & (1L << kModeSafe))) return;

	unsigned long width = entry->displayModeResolutionInfo->csHorizontalPixels;
	unsigned long height = entry->displayModeResolutionInfo->csVerticalLines;

	// one line for each size, whatever the refresh rates
	for (int i = 0; i < list->count; i++)
		if (list->choices[i].width == width && list->choices[i].height == height) return;
	if (list->count == SCREEN_CHOICES) return;

	// the depth in use, or else the deepest below it
	DMDepthInfoBlockPtr depths = entry->displayModeDepthBlockInfo;
	short best = 0;
	unsigned long depth_mode = 0;
	for (unsigned long i = 0; i < depths->depthBlockCount; i++)
	{
		short depth = depths->depthVPBlock[i].depthVPBlock->vpPixelSize;
		if (depth <= list->depth && depth > best)
		{
			best = depth;
			depth_mode = depths->depthVPBlock[i].depthSwitchInfo->csMode;
		}
	}
	if (best == 0) return;

	struct screen_choice* c = &list->choices[list->count++];
	memset(c, 0, sizeof(*c));
	c->width = width;
	c->height = height;
	c->mode = entry->displayModeResolutionInfo->csDisplayModeID;
	c->depth_mode = depth_mode;
	snprintf(c->name, sizeof(c->name), "%lu x %lu", width, height);
}

int screen_resolutions(GDHandle screen, struct screen_choice* choices)
{
	struct screen_choice now;
	DisplayIDType display;
	DMListIndexType modes = 0;
	DMListType list;

	if (!screen_current_resolution(screen, &now)) return 0;
	if (DMGetDisplayIDByGDevice(screen, &display, true) != noErr) return 0;
	if (DMNewDisplayModeList(display, 0, 0, &modes, &list) != noErr) return 0;

	struct collection found = { choices, 0, (**(**screen).gdPMap).pixelSize };
	DMDisplayModeListIteratorUPP each = NewDMDisplayModeListIteratorUPP(collect);
	for (DMListIndexType i = 0; i < modes; i++)
		DMGetIndexedDisplayModeFromList(list, i, 0, each, &found);
	DisposeDMDisplayModeListIteratorUPP(each);
	DMDisposeList(list);

	for (int i = 0; i < found.count; i++)
		choices[i].current = choices[i].width == now.width && choices[i].height == now.height;
	return found.count;
}

// The Mac doesn't always redraw by itself: covering everything for a moment
// leaves every window, and the desktop, to be painted afresh.
static void repaint(void)
{
	GrafPtr previous;
	GetPort(&previous);

	Rect all = (**GetGrayRgn()).rgnBBox;
	WindowPtr cover = NewWindow(NULL, &all, (ConstStr255Param)"\p", true, plainDBox, (WindowPtr)-1, false, 0);
	if (cover != NULL)
	{
		EventRecord event;
		for (int i = 0; i < 10; i++) WaitNextEvent(0, &event, 2, NULL);
		DisposeWindow(cover);
	}
	DrawMenuBar();
	SetPort(previous);
}

OSErr screen_set_depth(GDHandle screen, const struct screen_choice* choice)
{
	OSErr err = SetDepth(screen, choice->depth, 1 << gdDevType, (short)(choice->color << gdDevType));
	if (err == noErr) repaint();
	return err;
}

OSErr screen_set_resolution(GDHandle screen, const struct screen_choice* choice)
{
	Handle state;
	unsigned long depth_mode = choice->depth_mode;

	OSErr err = DMBeginConfigureDisplays(&state);
	if (err != noErr) return err;
	err = DMSetDisplayMode(screen, choice->mode, &depth_mode, 0, state);
	DMEndConfigureDisplays(state);

	if (err == noErr) repaint();
	return err;
}
