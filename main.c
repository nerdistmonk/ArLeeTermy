/*
 * ArLeeTermy, based on ssheven
 *
 * Copyright (c) 2020 by cy384 <cy384@cy384.com>
 * See LICENSE file for details
 */

#include "termy.h"
#include "console.h"
#include "programs.h"
#include "shell.h"
#include "ccs.h"
#include "away.h"
#include "remote.h"
#include "call.h"
#include "entropy.h"
#include <AppleEvents.h>
#include <ControlDefinitions.h>
#include <Controls.h>
#include <Devices.h>
#include <Dialogs.h>
#include <Files.h>
#include <Folders.h>
#include <Gestalt.h>
#include <Icons.h>
#include <MacMemory.h>
#include <Menus.h>
#include <Scrap.h>
#include <Script.h>
#include <Sound.h>
#include <StandardFile.h>
#include <TextUtils.h>

#include <stdio.h>

struct preferences prefs;

// maps virtual keycodes to (hopefully) ascii characters
// this will probably be weird for non-letter keypresses
static uint8_t keycode_to_ascii[256];

static void generate_key_mapping(void)
{
	// TODO this sucks
	// gets the currently loaded keymap resource
	// passes in the virtual keycode but without any previous state or modifiers
	// ignores the second byte if we're currently using a multibyte lang
	void* kchr = (void*)GetScriptManagerVariable(smKCHRCache);

	for (uint16_t i = 0; i < 256; i++)
	{
		UInt32 state = 0;
		keycode_to_ascii[i] = KeyTranslate(kchr, i, &state) & 0xff;
	}
}

// returns the control code for Control plus this key, or -1
static int control_code(uint8_t c)
{
	if (c >= 'a' && c <= 'z') return c - 'a' + 1;
	if (c >= '[' && c <= '_') return c - '[' + 27;
	return -1;
}

void set_window_title(WindowPtr w, const char* c_name, size_t length)
{
	Str255 pascal_name;
	if (length > 254) length = 254;
	memcpy(&pascal_name[1], c_name, length);
	pascal_name[0] = (unsigned char)length;

	SetWTitle(w, pascal_name);
}

static void save_prefs(void)
{
	short vref = 0;
	long dir = 0;
	FSSpec file;
	short ref = 0;

	if (FindFolder(kOnSystemDisk, kPreferencesFolderType, kCreateFolder, &vref, &dir) != noErr) return;

	// replace any existing file
	if (FSMakeFSSpec(vref, dir, (ConstStr255Param)PREFERENCES_FILENAME, &file) == noErr) FSpDelete(&file);
	if (FSpCreate(&file, TERMY_CREATOR, 'pref', smSystemScript) != noErr) return;
	if (FSpOpenDF(&file, fsRdWrPerm, &ref) != noErr) return;

	char buffer[512];
	long length = snprintf(buffer, sizeof(buffer), "%d\n%d\n%d\n%d\n%d\n%d\n%d\n%d\n%d\n%d\n%d\n%d\n%d\n"
			"%s\n%s\n%s\n",
			(int)prefs.display_mode, prefs.fg_color, prefs.bg_color, prefs.font_size, prefs.scrollback,
			prefs.folder_color, prefs.program_color, prefs.alias_color, prefs.prompt_color, prefs.completion,
			prefs.away_code, prefs.remote, prefs.remote_silent, prefs.number, prefs.question, prefs.answer);
	FSWrite(ref, &length, buffer);
	FSClose(ref);
}

// the next line of the file, cut to fit; returns where the one after starts
static const char* take_line(const char* from, char* to, size_t size)
{
	size_t len = strcspn(from, "\n");
	size_t n = len < size ? len : size - 1;

	memcpy(to, from, n);
	to[n] = '\0';
	return from[len] == '\n' ? from + len + 1 : from + len;
}

static void load_prefs(void)
{
	short vref = 0;
	long dir = 0;
	FSSpec file;
	short ref = 0;

	// defaults
	prefs.display_mode = TestDeviceAttribute(GetMainDevice(), gdDevType) ? COLOR : FASTEST;
	// green on black, where the screen can show it: with few colors it may not,
	// and black-and-white and gray screens get white on black
	int green = prefs.display_mode == COLOR && (**(**GetMainDevice()).gdPMap).pixelSize >= 4;
	prefs.fg_color = green ? greenColor : whiteColor;
	prefs.bg_color = blackColor;
	prefs.font_size = 9;
	prefs.scrollback = 500;
	prefs.folder_color = cyanColor;
	prefs.program_color = yellowColor;
	prefs.alias_color = magentaColor;
	prefs.prompt_color = 0;
	prefs.completion = 1;
	prefs.away_code = -1;
	prefs.remote = 1;
	prefs.remote_silent = 0;

	if (FindFolder(kOnSystemDisk, kPreferencesFolderType, kDontCreateFolder, &vref, &dir) != noErr) return;
	if (FSMakeFSSpec(vref, dir, (ConstStr255Param)PREFERENCES_FILENAME, &file) != noErr) return;
	if (FSpOpenDF(&file, fsRdPerm, &ref) != noErr) return;

	char buffer[512];
	long length = sizeof(buffer) - 1;
	FSRead(ref, &length, buffer);
	FSClose(ref);
	buffer[length] = '\0';

	int mode, fg, bg, size, scrollback;
	int folder, program, alias, prompt, completion, code, remote, silent;
	// older files stop short, the settings added since keeping their defaults
	int read = sscanf(buffer, "%d\n%d\n%d\n%d\n%d\n%d\n%d\n%d\n%d\n%d\n%d\n%d\n%d",
			&mode, &fg, &bg, &size, &scrollback, &folder, &program, &alias, &prompt, &completion, &code,
			&remote, &silent);
	if (read >= 4 && size >= 9 && size <= 36)
	{
		prefs.display_mode = mode == COLOR ? COLOR : FASTEST;
		prefs.fg_color = fg;
		prefs.bg_color = bg;
		prefs.font_size = size;
		if (read >= 5 && scrollback > 0 && scrollback <= HISTORY_MAX_LINES) prefs.scrollback = scrollback;
		if (read >= 8)
		{
			prefs.folder_color = folder;
			prefs.program_color = program;
			prefs.alias_color = alias;
		}
		if (read >= 10)
		{
			prefs.prompt_color = prompt;
			prefs.completion = completion != 0;
		}
		if (read >= 11 && code >= -1 && code <= 9999) prefs.away_code = code;
		if (read == 13)
		{
			prefs.remote = remote != 0;
			prefs.remote_silent = silent != 0;
		}

		const char* rest = buffer;
		for (int i = 0; i < 13; i++) rest = take_line(rest, prefs.number, 1);
		rest = take_line(rest, prefs.number, sizeof(prefs.number));
		rest = take_line(rest, prefs.question, sizeof(prefs.question));
		take_line(rest, prefs.answer, sizeof(prefs.answer));
	}
}

// borrowed from Retro68 sample code
// draws the "default" indicator around a button
static pascal void ButtonFrameProc(DialogRef dlg, DialogItemIndex itemNo)
{
	DialogItemType type;
	Handle itemH;
	Rect box;

	(void)itemNo;
	GetDialogItem(dlg, 1, &type, &itemH, &box);
	InsetRect(&box, -4, -4);
	PenSize(3, 3);
	FrameRoundRect(&box, 16, 16);
}

static void megabytes(Str255 text, unsigned long bytes)
{
	unsigned long tenths = (bytes / 1024 * 10 + 512) / 1024;
	text[0] = (unsigned char)snprintf((char*)&text[1], 255, "%lu.%lu MB", tenths / 10, tenths % 10);
}

static void display_about_box(void)
{
	ProcessSerialNumber self = { 0, kCurrentProcess };
	ProcessInfoRec process;
	Str255 used = "\p?", given = "\p?";

	memset(&process, 0, sizeof(process));
	process.processInfoLength = sizeof(process);
	if (GetProcessInformation(&self, &process) == noErr)
	{
		megabytes(used, process.processSize - process.processFreeMem);
		megabytes(given, process.processSize);
	}
	ParamText(used, given, (ConstStr255Param)"\p", (ConstStr255Param)"\p");

	DialogRef about = GetNewDialog(DLOG_ABOUT, 0, (WindowPtr)-1);

	UpdateDialog(about, about->visRgn);

	// four times its size, so each dot stays square
	DialogItemType type;
	Handle item;
	Rect box;
	GetDialogItem(about, 1, &type, &item, &box);
	SetPort(about);
	PlotIconID(&box, kAlignNone, kTransformNone, SSHEVEN_APPLICATION_ICON);

	while (!Button()) SystemTask();
	while (Button()) SystemTask();

	FlushEvents(everyEvent, 0);
	DisposeWindow(about);
}

static void paste(void)
{
	// GetScrap grows the handle as needed
	Handle buf = NewHandle(0);
	long offset = 0;
	long length = GetScrap(buf, 'TEXT', &offset);

	if (length > 0)
	{
		console_scroll(-con.history.count);
		HLock(buf);
		console_input(*buf, (size_t)length);
		HUnlock(buf);
	}

	DisposeHandle(buf);
}

static void copy(void)
{
	char* selection = NULL;
	size_t len = get_selection(&selection);
	if (selection == NULL || len == 0) return;

	if (ZeroScrap() != noErr || PutScrap((long)len, 'TEXT', selection) != noErr) SysBeep(30);
	free(selection);
}

static void save_output(void)
{
	StandardFileReply reply;
	short ref = 0;

	StandardPutFile((ConstStr255Param)"\pSave output as:", (ConstStr255Param)"\pArLeeTermy Output", &reply);
	if (!reply.sfGood) return;

	OSErr err = reply.sfReplacing ? FSpDelete(&reply.sfFile) : noErr;
	if (err == noErr) err = FSpCreate(&reply.sfFile, 'ttxt', 'TEXT', reply.sfScript);
	if (err == noErr)
	{
		err = FSpOpenDF(&reply.sfFile, fsWrPerm, &ref);
		if (err == noErr)
		{
			err = console_save_text(ref);
			OSErr closed = FSClose(ref);
			if (err == noErr) err = closed;
		}
		if (err != noErr) FSpDelete(&reply.sfFile); // half a file is no use
		FlushVol(NULL, reply.sfFile.vRefNum);
	}

	if (err != noErr) SysBeep(30);
}

// menu items in the color popups, in order
static const int menu_colors[] = { blackColor, redColor, greenColor, yellowColor, blueColor, magentaColor, cyanColor, whiteColor };
static const int menu_font_sizes[] = { 9, 10, 12, 14, 18, 24, 36 };
static const int menu_scrollbacks[] = { 100, 500, 1000, HISTORY_MAX_LINES };

static short menu_item_for(int value, const int* values, int count)
{
	for (int i = 0; i < count; i++)
	{
		if (values[i] == value) return (short)(i + 1);
	}
	return 1;
}

#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))

static ControlHandle dialog_control(DialogPtr dlg, short item, int value)
{
	DialogItemType type;
	Handle itemH;
	Rect box;

	GetDialogItem(dlg, item, &type, &itemH, &box);
	SetControlValue((ControlHandle)itemH, (short)value);
	return (ControlHandle)itemH;
}

static WindowPtr next_window(WindowPtr w)
{
	return (WindowPtr)((WindowPeek)w)->nextWindow;
}

// Preferences apply to every terminal window
static void apply_prefs(int font_changed)
{
	struct console* selected = current_console;

	for (WindowPtr w = FrontWindow(); w != NULL; w = next_window(w))
	{
		struct console* c = console_for_window(w);
		if (c == NULL) continue;

		console_select(c);
		if (font_changed) font_size_change();
		history_trim(&c->history, prefs.scrollback);
		if (c->view > c->history.count) c->view = c->history.count;
		update_console_colors();
	}

	console_select(selected);
}

// reads the away code field: 4 digits, or nothing for no code
static int typed_code(Handle field, int* code)
{
	Str255 text;
	GetDialogItemText(field, text);

	*code = -1;
	if (text[0] == 0) return 1;
	if (text[0] != 4) return 0;

	int value = 0;
	for (int i = 1; i <= 4; i++)
	{
		if (text[i] < '0' || text[i] > '9') return 0;
		value = value * 10 + text[i] - '0';
	}
	*code = value;
	return 1;
}

// a dialog's text field as a C string; 0 if it is too long
static int field_text(DialogPtr dlg, short item, char* text, size_t size)
{
	DialogItemType type;
	Handle field;
	Rect box;
	Str255 typed;

	GetDialogItem(dlg, item, &type, &field, &box);
	GetDialogItemText(field, typed);
	if (typed[0] >= size) return 0;
	memcpy(text, &typed[1], typed[0]);
	text[typed[0]] = '\0';
	return 1;
}

static void set_field(DialogPtr dlg, short item, const char* text)
{
	DialogItemType type;
	Handle field;
	Rect box;
	Str255 typed;

	typed[0] = (unsigned char)strlen(text);
	memcpy(&typed[1], text, typed[0]);
	GetDialogItem(dlg, item, &type, &field, &box);
	SetDialogItemText(field, typed);
}

static void calling_window(void)
{
	DialogPtr dlg = GetNewDialog(DLOG_CALLING, 0, (WindowPtr)-1);

	DialogItemType type;
	Handle itemH;
	Rect box;
	GetDialogItem(dlg, 2, &type, &itemH, &box);
	SetDialogItem(dlg, 2, type, (Handle)NewUserItemUPP(&ButtonFrameProc), &box);

	char number[16] = "";
	if (prefs.number[0] != '\0') snprintf(number, sizeof(number), "%.3s-%.4s", prefs.number, prefs.number + 3);
	set_field(dlg, 5, number);
	set_field(dlg, 8, prefs.question);
	set_field(dlg, 10, prefs.answer);
	SelectDialogItemText(dlg, 5, 0, 32767);

	for (;;)
	{
		short item;
		ModalDialog(NULL, &item);
		if (item == 3) break; // cancel
		if (item != 1) continue;

		char typed[32], digits[CALL_DIGITS], question[sizeof(prefs.question)], answer[sizeof(prefs.answer)];
		short bad = 0;
		if (!field_text(dlg, 5, typed, sizeof(typed)) || (typed[0] != '\0' && !call_number(typed, digits))) bad = 5;
		else if (!field_text(dlg, 8, question, sizeof(question))) bad = 8;
		else if (!field_text(dlg, 10, answer, sizeof(answer))) bad = 10;
		if (bad != 0)
		{
			// leave it selected to be typed again
			SysBeep(30);
			SelectDialogItemText(dlg, bad, 0, 32767);
			continue;
		}

		memset(prefs.number, 0, sizeof(prefs.number));
		if (typed[0] != '\0') memcpy(prefs.number, digits, CALL_DIGITS);
		strcpy(prefs.question, question);
		strcpy(prefs.answer, answer);
		save_prefs();
		break;
	}

	DisposeDialog(dlg);
}

static void preferences_window(void)
{
	DialogPtr dlg = GetNewDialog(DLOG_PREFERENCES, 0, (WindowPtr)-1);
	InitCursor();

	DialogItemType type;
	Handle itemH;
	Rect box;

	// draw default button indicator around the OK button
	GetDialogItem(dlg, 2, &type, &itemH, &box);
	SetDialogItem(dlg, 2, type, (Handle)NewUserItemUPP(&ButtonFrameProc), &box);

	ControlHandle mode_menu = dialog_control(dlg, 6, prefs.display_mode + 1);
	ControlHandle bg_menu = dialog_control(dlg, 7, menu_item_for(prefs.bg_color, menu_colors, COUNT(menu_colors)));
	ControlHandle fg_menu = dialog_control(dlg, 8, menu_item_for(prefs.fg_color, menu_colors, COUNT(menu_colors)));
	ControlHandle size_menu = dialog_control(dlg, 10, menu_item_for(prefs.font_size, menu_font_sizes, COUNT(menu_font_sizes)));
	ControlHandle scrollback_menu = dialog_control(dlg, 13,
			menu_item_for(prefs.scrollback, menu_scrollbacks, COUNT(menu_scrollbacks)));
	ControlHandle folder_menu = dialog_control(dlg, 15, menu_item_for(prefs.folder_color, menu_colors, COUNT(menu_colors)));
	ControlHandle program_menu = dialog_control(dlg, 17, menu_item_for(prefs.program_color, menu_colors, COUNT(menu_colors)));
	ControlHandle alias_menu = dialog_control(dlg, 19, menu_item_for(prefs.alias_color, menu_colors, COUNT(menu_colors)));

	// "Same as text" comes before the colors
	int prompt_item = prefs.prompt_color == 0 ? 1 : 1 + menu_item_for(prefs.prompt_color, menu_colors, COUNT(menu_colors));
	ControlHandle prompt_menu = dialog_control(dlg, 21, prompt_item);
	ControlHandle completion_box = dialog_control(dlg, 22, prefs.completion);
	ControlHandle remote_box = dialog_control(dlg, 26, prefs.remote);
	ControlHandle silent_box = dialog_control(dlg, 27, prefs.remote_silent);
	// "silently" means nothing with the commands turned off
	HiliteControl(silent_box, prefs.remote ? 0 : 255);

	Handle code_field;
	GetDialogItem(dlg, 24, &type, &code_field, &box);
	if (prefs.away_code >= 0)
	{
		Str255 text = "\p0000";
		for (int i = 4, value = prefs.away_code; i > 0; i--, value /= 10) text[i] = (unsigned char)('0' + value % 10);
		SetDialogItemText(code_field, text);
	}

	short item;
	int code = -1;
	for (;;)
	{
		ModalDialog(NULL, &item);
		if (item == 22) SetControlValue(completion_box, (short)!GetControlValue(completion_box));
		if (item == 26)
		{
			SetControlValue(remote_box, (short)!GetControlValue(remote_box));
			HiliteControl(silent_box, GetControlValue(remote_box) ? 0 : 255);
		}
		if (item == 27 && GetControlValue(remote_box))
			SetControlValue(silent_box, (short)!GetControlValue(silent_box));
		if (item == 11) break; // cancel
		if (item == 28)
		{
			calling_window();
			SetPort(dlg);
		}
		if (item != 1) continue;
		if (typed_code(code_field, &code)) break;

		// not a code: leave it selected to be typed again
		SysBeep(30);
		SelectDialogItemText(dlg, 24, 0, 32767);
	}

	if (item == 1)
	{
		int new_font_size = menu_font_sizes[GetControlValue(size_menu) - 1];

		prefs.display_mode = GetControlValue(mode_menu) == 2 ? COLOR : FASTEST;
		prefs.bg_color = menu_colors[GetControlValue(bg_menu) - 1];
		prefs.fg_color = menu_colors[GetControlValue(fg_menu) - 1];
		prefs.folder_color = menu_colors[GetControlValue(folder_menu) - 1];
		prefs.program_color = menu_colors[GetControlValue(program_menu) - 1];
		prefs.alias_color = menu_colors[GetControlValue(alias_menu) - 1];
		int chosen = GetControlValue(prompt_menu);
		prefs.prompt_color = chosen == 1 ? 0 : menu_colors[chosen - 2];
		prefs.completion = GetControlValue(completion_box);
		prefs.away_code = code;
		prefs.remote = GetControlValue(remote_box);
		prefs.remote_silent = GetControlValue(silent_box);

		int font_changed = new_font_size != prefs.font_size;
		prefs.font_size = new_font_size;
		prefs.scrollback = menu_scrollbacks[GetControlValue(scrollback_menu) - 1];

		save_prefs();
		DisposeDialog(dlg);
		apply_prefs(font_changed);
	}
	else
	{
		DisposeDialog(dlg);
	}

	FlushEvents(everyEvent, 0);
}

// a terminal with the shell in it; returns 0 if out of memory
static int new_shell_window(void)
{
	if (console_new(0) == NULL)
	{
		SysBeep(30);
		return 0;
	}

	printf_i("ArLeeTermy " TERMY_VERSION "\r\n");
	shell_start();
	return 1;
}

// returns 1 if quit selected, else 0
static int process_menu_select(long result)
{
	int quit = 0;
	short menu = (short)((result >> 16) & 0xFFFF);
	short item = (short)(result & 0xFFFF);
	Str255 name;

	switch (menu)
	{
		case MENU_APPLE:
			if (item == 1)
			{
				display_about_box();
			}
			else
			{
				GetMenuItemText(GetMenuHandle(menu), item, name);
				OpenDeskAcc(name);
			}
			break;

		case MENU_FILE:
			if (item == 1) new_shell_window();
			if (item == 2) save_output();
			if (item == 4)
			{
				preferences_window();
				remote_apply_prefs(new_shell_window);
			}
			if (item == 6) quit = 1;
			break;

		case MENU_EDIT:
			if (item == 4) copy();
			if (item == 5) paste();
			break;

		default:
			break;
	}

	HiliteMenu(0);
	return quit;
}

static void resize_con_window(WindowPtr eventWin, const EventRecord* event)
{
	clear_selection();

	// minimum and maximum window size
	Rect limits = { .top = (short)(con.cell_height*2 + 2 + con.bar),
		.bottom = (short)(con.cell_height*100 + 2 + con.bar),
		.left = (short)(con.cell_width*10 + 4),
		.right = (short)(con.cell_width*200 + 4) };

	long grow = GrowWindow(eventWin, event->where, &limits);

	if (grow != 0)
	{
		int height = (grow >> 16) & 0xFFFF;
		int width = grow & 0xFFFF;

		// snap to a size without extra pixels outside a cell
		short next_height = (short)(height - ((height - 4 - con.bar) % con.cell_height));
		short next_width = (short)(width - ((width - 4) % con.cell_width));
		int columns = (next_width - 4)/con.cell_width;
		int rows = (next_height - 2 - con.bar)/con.cell_height;

		if (!console_has_room(rows, columns, columns * rows > con.size_x * con.size_y))
		{
			SysBeep(30);
			return;
		}

		SizeWindow(eventWin, next_width, next_height, true);
		EraseRect(&(con.win->portRect));
		InvalRect(&(con.win->portRect));

		con.size_x = (short)columns;
		con.size_y = (short)rows;

		console_resize();
	}
}

// returns 1 if quit was typed, else 0
static int handle_keypress(const EventRecord* event)
{
	unsigned char c = event->message & charCodeMask;

	if (!c) return 0;

	// Page Up and Page Down, or Option with the up and down arrows
	int up = c == kPageUpCharCode || (c == kUpArrowCharCode && (event->modifiers & optionKey));
	int down = c == kPageDownCharCode || (c == kDownArrowCharCode && (event->modifiers & optionKey));
	if ((up || down) && !(event->modifiers & cmdKey))
	{
		console_scroll(up ? con.size_y - 1 : 1 - con.size_y);
		return 0;
	}

	if (event->modifiers & cmdKey)
	{
		if (event->what == autoKey) return 0;
		if (c == 'q') return 1;
		if (c == 'n') new_shell_window();
		if (c == 'v') paste();
		if (c == 'c') copy();
		return 0;
	}

	// typing comes back to the present
	console_scroll(-con.history.count);

	// Tab finishes a name at the shell's prompt; programs get it as usual
	if (c == kTabCharCode && prefs.completion && con.owner == OWNER_SHELL
			&& !(event->modifiers & (controlKey | optionKey)))
	{
		shell_tab((event->modifiers & shiftKey) != 0);
		return 0;
	}

	// the key without any modifiers
	uint8_t plain = keycode_to_ascii[(event->message & keyCodeMask) >> 8];
	char out;

	if (event->modifiers & controlKey && control_code(plain) >= 0)
	{
		out = (char)control_code(plain);
		console_input(&out, 1);
		return 0;
	}

	// at the shell's prompt Option types the Mac's symbols, as anywhere else
	if (event->modifiers & optionKey && con.owner == OWNER_SHELL
			&& c >= 32 && c != kDeleteCharCode && key_to_vterm[c] == VTERM_KEY_NONE)
	{
		out = (char)c;
		console_input(&out, 1);
		return 0;
	}

	// with Option, printable characters are sent as they are
	if (!(event->modifiers & optionKey && c >= 32 && c <= 126))
	{
		// otherwise Option sends an escape first
		if (event->modifiers & optionKey) console_input("\033", 1);

		if (key_to_vterm[c] != VTERM_KEY_NONE)
		{
			vterm_keyboard_key(con.vterm, (VTermKey)key_to_vterm[c], VTERM_MOD_NONE);
			return 0;
		}

		if (event->modifiers & optionKey) c = plain;
	}

	out = (char)c;
	console_input(&out, 1);
	return 0;
}

static void redraw(WindowPtr w)
{
	struct console* c = console_for_window(w);
	if (c != NULL) console_select(c);

	BeginUpdate(w);
	if (c != NULL) draw_screen(&(w->portRect));
	EndUpdate(w);
}

// for long jobs: repaints the window and says if Command-period was typed
int user_cancelled(void)
{
	EventRecord event;
	int cancelled = 0;

	// other typing is thrown away meanwhile
	while (GetOSEvent(keyDownMask | autoKeyMask, &event))
		if ((event.modifiers & cmdKey) && (event.message & charCodeMask) == '.') cancelled = 1;

	redraw(con.win);
	return cancelled;
}

// input goes to the front window, so select its terminal
static void select_front(void)
{
	struct console* c = console_for_window(FrontWindow());
	if (c != NULL) console_select(c);
}

// returns 1 if that was the last terminal window
static int close_window(WindowPtr w)
{
	struct console* c = console_for_window(w);
	if (c == NULL) return 0;

	programs_window_closing(c);
	remote_window_closing(c);
	shell_closing(c);
	console_close(c);
	select_front();
	return current_console == NULL;
}

// a script the Finder asked for goes in the front window, if that is free
static void open_scripts(void)
{
	if (!script_asked_for()) return;

	select_front();
	if (current_console == NULL || !shell_is_idle())
	{
		if (!new_shell_window())
		{
			script_drop_asked();
			return;
		}
	}
	script_open_asked();
}

static void event_loop(void)
{
	int quit = 0;
	EventRecord event;
	WindowPtr eventWin;
	Point mouse;

	// maximum length of time to sleep, in ticks
	unsigned long sleep_time = GetCaretTime() / 4;

	do
	{
		// drawing a background window leaves it selected
		select_front();

		while (!ccs_spiked() && !WaitNextEvent(everyEvent, &event, shell_busy() ? 0 : sleep_time, NULL))
		{
			shell_idle();
			check_cursor();
			redraw(con.win);
		}
		if (ccs_spiked()) break; // without asking about anything
		shell_idle();
		open_scripts();
		entropy_stir(&event, sizeof(event));

		// might need to toggle our cursor even if we got an event
		select_front();
		check_cursor();

		switch (event.what)
		{
			case updateEvt:
				redraw((WindowPtr)event.message);
				break;

			case activateEvt:
			{
				struct console* c = console_for_window((WindowPtr)event.message);
				if (c != NULL)
				{
					// only the front window shows a cursor
					console_select(c);
					if (!(event.modifiers & activeFlag)) c->cursor_state = 0;
					InvalRect(&(c->win->portRect));
				}
				break;
			}

			case keyDown:
			case autoKey:
				quit = handle_keypress(&event);
				break;

			case mouseDown:
				switch (FindWindow(event.where, &eventWin))
				{
					case inDrag:
						// allow the window to be dragged anywhere on any monitor
						DragWindow(eventWin, event.where, &(*(GetGrayRgn()))->rgnBBox);
						break;

					case inGrow:
						if (eventWin != FrontWindow()) SelectWindow(eventWin);
						else resize_con_window(eventWin, &event);
						break;

					case inGoAway:
						if (TrackGoAway(eventWin, event.where)) quit = close_window(eventWin);
						break;

					case inMenuBar:
						quit = process_menu_select(MenuSelect(event.where));
						break;

					case inSysWindow:
						SystemClick(&event, eventWin);
						break;

					case inContent:
						// the first click on a background window only brings it forward
						if (eventWin != FrontWindow())
						{
							SelectWindow(eventWin);
							break;
						}
						GetMouse(&mouse);
						mouse_click(mouse, true);
						break;
				}
				break;

			case mouseUp:
				// only tell the console to lift the mouse if we clicked through it
				if (con.mouse_state)
				{
					GetMouse(&mouse);
					mouse_click(mouse, false);
				}
				break;

			case kHighLevelEvent:
				AEProcessAppleEvent(&event);
				if (programs_quit_requested()) quit = 1;
				break;
		}

		away_run();
		if (programs_quit_requested()) quit = 1;
	} while (!quit);

	// a resolution still being tried is not kept
	shell_closing(NULL);

	for (WindowPtr w = FrontWindow(); w != NULL; w = next_window(w))
	{
		struct console* c = console_for_window(w);
		if (c != NULL) programs_window_closing(c);
	}
}

int main(void)
{
	// expands the application heap to its maximum requested size
	MaxApplZone();
	MoreMasters();
	MoreMasters();

	InitGraf(&qd.thePort);
	InitFonts();
	InitWindows();
	InitMenus();
	TEInit();
	InitDialogs(NULL);
	InitCursor();

	long cpu = 0;
	long fpu = gestaltNoFPU;
	int old_cpu = Gestalt(gestaltProcessorType, &cpu) == noErr && cpu < gestalt68020;
	// the build does its sums on the FPU, which 68LC040s and many Macs lack
	if (old_cpu || Gestalt(gestaltFPUType, &fpu) != noErr || fpu == gestaltNoFPU)
	{
		StopAlert(ALRT_CPU_BAD, NULL);
		return 1;
	}

	load_prefs();

	SetMenuBar(GetNewMBar(MBAR_TERMY));
	AppendResMenu(GetMenuHandle(MENU_APPLE), 'DRVR');

	// disable edit menu items which are not implemented
	MenuHandle edit = GetMenuHandle(MENU_EDIT);
	DisableItem(edit, 1);
	DisableItem(edit, 3);
	DisableItem(edit, 6);
	DisableItem(edit, 7);
	DisableItem(edit, 9);

	DrawMenuBar();

	generate_key_mapping();
	console_setup();
	programs_setup();
	remote_setup();
	script_setup();
	entropy_load();
	if (!new_shell_window()) return 1;
	redraw(con.win);

	event_loop();
	entropy_save();

	return 0;
}
