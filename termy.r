#include "constants.r"
#include "icons.r"

#include "Dialogs.r"
#include "Processes.r"
#include "MacTypes.r"
#include "Finder.r"
#include "Menus.r"
#include "Controls.r"
#include "ControlDefinitions.r"

resource 'DLOG' (DLOG_ABOUT, purgeable) {
	{0, 0, 148, 420},
	dBoxProc,
	visible,
	goAway,
	0,
	DITL_ABOUT,
	"",
	centerMainScreen
};

resource 'DITL' (DITL_ABOUT, purgeable) {
	{
		{ 10, 10, 138, 138 },
		Picture { enabled, PICT_ABOUT };

		{ 34, 160, 54, 410},
		StaticText { disabled, "ArLeeTermy" };

		{ 64, 160, 84, 410},
		StaticText { disabled, TERMY_LONG_VERSION };

		{ 94, 160, 114, 410},
		StaticText { disabled, "github.com/nerdistmonk/ArLeeTermy" };
	}
};

resource 'DITL' (DITL_CPU_BAD) {
	{
		{ 50, 260, 70, 340 },
		Button { enabled, "OK" };

		{ 10, 70, 30, 340 },
		StaticText { enabled, "ArLeeTermy requires a 68020 or later!" };
	}
};

resource 'ALRT' (ALRT_CPU_BAD, purgeable) {
	{ 50, 100, 50+80, 100+350 },
	DITL_CPU_BAD,

	/* OK means draw default border on first button */
	{
		OK, visible, silent,
		OK, visible, silent,
		OK, visible, silent,
		OK, visible, silent
	},
	alertPositionMainScreen
};

resource 'SIZE' (-1) {
	reserved,
	acceptSuspendResumeEvents,
	reserved,
	canBackground,
	doesActivateOnFGSwitch,
	backgroundAndForeground,
	dontGetFrontClicks,
	ignoreChildDiedEvents,
	is32BitCompatible,
	isHighLevelEventAware,
	onlyLocalHLEvents,
	notStationeryAware,
	dontUseTextEditServices,
	reserved,
	reserved,
	reserved,
	TERMY_PARTITION,
	TERMY_PARTITION
};

resource 'vers' (1, purgeable) {
	TERMY_VERSION_MAJOR, TERMY_VERSION_MINOR,
	development, 0x01,
	verUS,
	TERMY_VERSION,
	TERMY_LONG_VERSION
};

/* signature resource */
type 'ArLT' as 'STR ';
resource 'ArLT' (0, purgeable) {
	"ArLeeTermy " TERMY_VERSION
};

/* application -> icon relation */
resource 'FREF' (SSHEVEN_APPLICATION_ICON, purgeable) {
	'APPL', 0, ""
};

resource 'BNDL' (128, purgeable) {
	TERMY_CREATOR, 0,
	{
		'ICN#', {0, SSHEVEN_APPLICATION_ICON, 1, SSHEVEN_FILE_ICON},
		'FREF', {0, SSHEVEN_APPLICATION_ICON, 1, SSHEVEN_FILE_ICON}
	}
};

resource 'MBAR' (MBAR_TERMY, preload)
{
	{ MENU_APPLE, MENU_FILE, MENU_EDIT };
};

resource 'MENU' (MENU_APPLE) {
	MENU_APPLE, textMenuProc;
	allEnabled, enabled;
	apple;
	{
		"About ArLeeTermy...", noIcon, noKey, noMark, plain;
		"-", noIcon, noKey, noMark, plain;
	}
};

resource 'MENU' (MENU_FILE) {
	MENU_FILE, textMenuProc;
	allEnabled, enabled;
	"File";
	{
		"New Window", noIcon, "N", noMark, plain;
		"-", noIcon, noKey, noMark, plain;
		"Preferences...", noIcon, noKey, noMark, plain;
		"-", noIcon, noKey, noMark, plain;
		"Quit", noIcon, "Q", noMark, plain;
	}
};

resource 'MENU' (MENU_EDIT) {
	MENU_EDIT, textMenuProc;
	allEnabled, enabled;
	"Edit";
	{
		"Undo", noIcon, "Z", noMark, plain;
		"-", noIcon, noKey, noMark, plain;
		"Cut", noIcon, "X", noMark, plain;
		"Copy", noIcon, "C", noMark, plain;
		"Paste", noIcon, "V", noMark, plain;
		"Clear", noIcon, noKey, noMark, plain;
		"Select All", noIcon, "A", noMark, plain;
		"-", noIcon, noKey, noMark, plain;
		"Show Clipboard", noIcon, noKey, noMark, plain;
	}
};

resource 'MENU' (MENU_COLOR) {
	MENU_COLOR, textMenuProc;
	allEnabled, enabled;
	"Color";
	{
		"Black", noIcon, noKey, noMark, plain;
		"Red", noIcon, noKey, noMark, plain;
		"Green", noIcon, noKey, noMark, plain;
		"Yellow", noIcon, noKey, noMark, plain;
		"Blue", noIcon, noKey, noMark, plain;
		"Magenta", noIcon, noKey, noMark, plain;
		"Cyan", noIcon, noKey, noMark, plain;
		"White", noIcon, noKey, noMark, plain;
	}
};

resource 'MENU' (MENU_TERM_TYPE) {
	MENU_TERM_TYPE, textMenuProc;
	allEnabled, enabled;
	"Type";
	{
		"Monochrome (faster)", noIcon, noKey, noMark, plain;
		"Color (slower)", noIcon, noKey, noMark, plain;
	}
};

resource 'MENU' (MENU_FONT_SIZE) {
	MENU_FONT_SIZE, textMenuProc;
	allEnabled, enabled;
	"Size";
	{
		"9", noIcon, noKey, noMark, plain;
		"10", noIcon, noKey, noMark, plain;
		"12", noIcon, noKey, noMark, plain;
		"14", noIcon, noKey, noMark, plain;
		"18", noIcon, noKey, noMark, plain;
		"24", noIcon, noKey, noMark, plain;
		"36", noIcon, noKey, noMark, plain;
	}
};

resource 'MENU' (MENU_SCROLLBACK) {
	MENU_SCROLLBACK, textMenuProc;
	allEnabled, enabled;
	"Scrollback";
	{
		"100 lines", noIcon, noKey, noMark, plain;
		"500 lines", noIcon, noKey, noMark, plain;
		"1000 lines", noIcon, noKey, noMark, plain;
		"2000 lines", noIcon, noKey, noMark, plain;
	}
};

resource 'CNTL' (CNTL_PREF_SCROLLBACK) {
	{ 0, 0, 19, 150 },
	popupTitleLeftJust,
	visible,
	0,
	MENU_SCROLLBACK,
	popupMenuProc,
	0,
	""
};

resource 'DLOG' (DLOG_PREFERENCES) {
	{ 50, 100, 235, 420 },
	dBoxProc,
	visible,
	noGoAway,
	0,
	DITL_PREFERENCES,
	"",
	centerMainScreen
};

resource 'DITL' (DITL_PREFERENCES) {
	{
		{ 155, 230, 175, 310 },
		Button { enabled, "OK" };

		{ 190-10-20-5, 320-10-80-5, 190-10+5, 320-10+5 }, /* box for border */
		UserItem { enabled };

		{ 10, 35, 28, 130 },
		StaticText { enabled, "Terminal type: " };

		{ 40, 10, 58, 130 },
		StaticText { enabled, "Background color: " };

		{ 70, 12, 88, 132 },
		StaticText { enabled, "Foreground color: " };

		{ 10, 150, 29, 300 },
		Control { enabled, CNTL_PREF_TERM_TYPE };

		{ 40, 150, 59, 300 },
		Control { enabled, CNTL_PREF_BG_COLOR };

		{ 70, 150, 89, 300 },
		Control { enabled, CNTL_PREF_FG_COLOR };

		{ 100, 66, 118, 132 },
		StaticText { enabled, "Font Size: " };

		{ 100, 150, 119, 300 },
		Control { enabled, CNTL_PREF_FONT_SIZE };

		{ 155, 10, 175, 90 },
		Button { enabled, "Cancel" };

		{ 130, 57, 148, 132 },
		StaticText { disabled, "Scrollback: " };

		{ 130, 150, 149, 300 },
		Control { enabled, CNTL_PREF_SCROLLBACK };
	}
};

resource 'CNTL' (CNTL_PREF_FG_COLOR) {
	{ 0, 0, 19, 150 },
	popupTitleLeftJust,
	visible,
	0,
	MENU_COLOR,
	popupMenuProc,
	0,
	""
};

resource 'CNTL' (CNTL_PREF_BG_COLOR) {
	{ 0, 0, 19, 150 },
	popupTitleLeftJust,
	visible,
	0,
	MENU_COLOR,
	popupMenuProc,
	0,
	""
};

resource 'CNTL' (CNTL_PREF_TERM_TYPE) {
	{ 0, 0, 19, 150 },
	popupTitleLeftJust,
	visible,
	0,
	MENU_TERM_TYPE,
	popupMenuProc,
	0,
	""
};

resource 'CNTL' (CNTL_PREF_FONT_SIZE) {
	{ 0, 0, 19, 150 },
	popupTitleLeftJust,
	visible,
	0,
	MENU_FONT_SIZE,
	popupMenuProc,
	0,
	""
};
