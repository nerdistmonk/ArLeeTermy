#include "constants.r"
#include "appicon.r"
#include "scripticon.r"

#include "Dialogs.r"
#include "Processes.r"
#include "MacTypes.r"
#include "Finder.r"
#include "Menus.r"
#include "Controls.r"
#include "ControlDefinitions.r"

resource 'DLOG' (DLOG_ABOUT, purgeable) {
	{0, 0, 148, 490},
	dBoxProc,
	visible,
	goAway,
	0,
	DITL_ABOUT,
	"",
	centerMainScreen
};

/* an empty color table, so that the box can show the icon in color */
data 'dctb' (DLOG_ABOUT, purgeable) {
	$"0000 0000 0000 FFFF"
};

resource 'DITL' (DITL_ABOUT, purgeable) {
	{
		{ 10, 10, 138, 138 }, /* the app icon is drawn here */
		UserItem { disabled };

		{ 34, 160, 54, 480},
		StaticText { disabled, "ArLeeTermy - Version " TERMY_VERSION " reporting for duty" };

		{ 72, 160, 90, 480},
		StaticText { disabled, "Memory: ^0 used of ^1" };

		{ 94, 160, 112, 480},
		StaticText { disabled, "github.com/nerdistmonk/ArLeeTermy" };
	}
};

resource 'DITL' (DITL_CPU_BAD) {
	{
		{ 50, 260, 70, 340 },
		Button { enabled, "OK" };

		{ 10, 70, 30, 340 },
		StaticText { enabled, "ArLeeTermy needs a 68020 and an FPU!" };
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

/* .sarge scripts */
resource 'FREF' (SSHEVEN_FILE_ICON, purgeable) {
	'TEXT', 1, ""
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
		"Save Output...", noIcon, noKey, noMark, plain;
		"-", noIcon, noKey, noMark, plain;
		"Preferences...", noIcon, noKey, noMark, plain;
		"Fill Screen", noIcon, noKey, noMark, plain;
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

resource 'CNTL' (CNTL_PREF_FOLDER_COLOR) {
	{ 0, 0, 19, 150 },
	popupTitleLeftJust,
	visible,
	0,
	MENU_COLOR,
	popupMenuProc,
	0,
	""
};

resource 'CNTL' (CNTL_PREF_PROGRAM_COLOR) {
	{ 0, 0, 19, 150 },
	popupTitleLeftJust,
	visible,
	0,
	MENU_COLOR,
	popupMenuProc,
	0,
	""
};

resource 'CNTL' (CNTL_PREF_ALIAS_COLOR) {
	{ 0, 0, 19, 150 },
	popupTitleLeftJust,
	visible,
	0,
	MENU_COLOR,
	popupMenuProc,
	0,
	""
};

resource 'DLOG' (DLOG_PREFERENCES) {
	{ 20, 20, 300, 512 },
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
		{ 250, 402, 270, 482 },
		Button { enabled, "OK" };

		{ 245, 397, 275, 487 }, /* box for border */
		UserItem { enabled };

		{ 12, 10, 30, 90 },
		StaticText { enabled, "Terminal:" };

		{ 37, 260, 55, 352 },
		StaticText { enabled, "Background:" };

		{ 12, 260, 30, 352 },
		StaticText { enabled, "Text:" };

		{ 12, 90, 31, 250 },
		Control { enabled, CNTL_PREF_TERM_TYPE };

		{ 37, 355, 56, 487 },
		Control { enabled, CNTL_PREF_BG_COLOR };

		{ 12, 355, 31, 487 },
		Control { enabled, CNTL_PREF_FG_COLOR };

		{ 37, 10, 55, 90 },
		StaticText { enabled, "Font size:" };

		{ 37, 90, 56, 250 },
		Control { enabled, CNTL_PREF_FONT_SIZE };

		{ 250, 305, 270, 385 },
		Button { enabled, "Cancel" };

		{ 62, 10, 80, 90 },
		StaticText { disabled, "Scrollback:" };

		{ 62, 90, 81, 250 },
		Control { enabled, CNTL_PREF_SCROLLBACK };

		{ 62, 260, 80, 352 },
		StaticText { disabled, "Folders:" };

		{ 62, 355, 81, 487 },
		Control { enabled, CNTL_PREF_FOLDER_COLOR };

		{ 87, 260, 105, 352 },
		StaticText { disabled, "Programs:" };

		{ 87, 355, 106, 487 },
		Control { enabled, CNTL_PREF_PROGRAM_COLOR };

		{ 112, 260, 130, 352 },
		StaticText { disabled, "Aliases:" };

		{ 112, 355, 131, 487 },
		Control { enabled, CNTL_PREF_ALIAS_COLOR };

		{ 137, 260, 155, 352 },
		StaticText { disabled, "Prompt:" };

		{ 137, 355, 156, 487 },
		Control { enabled, CNTL_PREF_PROMPT_COLOR };

		{ 90, 90, 108, 250 },
		CheckBox { enabled, "Tab completion" };

		{ 170, 10, 188, 90 },
		StaticText { disabled, "Away code:" };

		{ 170, 94, 186, 140 },
		EditText { enabled, "" };

		{ 170, 150, 188, 250 },
		StaticText { disabled, "4 digits" };

		{ 198, 10, 216, 330 },
		CheckBox { enabled, "Let other programs send commands" };

		{ 220, 30, 238, 330 },
		CheckBox { enabled, "...silently, with no window" };

		{ 250, 10, 270, 110 },
		Button { enabled, "Calling..." }
	}
};

resource 'DLOG' (DLOG_CALLING) {
	{ 40, 40, 204, 452 },
	dBoxProc,
	visible,
	noGoAway,
	0,
	DITL_CALLING,
	"",
	centerMainScreen
};

resource 'DITL' (DITL_CALLING) {
	{
		{ 132, 320, 152, 400 },
		Button { enabled, "OK" };

		{ 127, 315, 157, 405 }, /* box for border */
		UserItem { enabled };

		{ 132, 220, 152, 300 },
		Button { enabled, "Cancel" };

		{ 14, 10, 30, 140 },
		StaticText { disabled, "My number:" };

		{ 14, 148, 30, 238 },
		EditText { enabled, "" };

		{ 14, 250, 30, 400 },
		StaticText { disabled, "7 digits" };

		{ 46, 10, 62, 140 },
		StaticText { disabled, "Security question:" };

		{ 46, 148, 62, 400 },
		EditText { enabled, "" };

		{ 78, 10, 94, 140 },
		StaticText { disabled, "Answer:" };

		{ 78, 148, 94, 400 },
		EditText { enabled, "" };

		{ 104, 148, 122, 400 },
		StaticText { disabled, "Capitals don't matter." }
	}
};

resource 'MENU' (MENU_PROMPT_COLOR) {
	MENU_PROMPT_COLOR, textMenuProc;
	allEnabled, enabled;
	"Prompt";
	{
		"Same as text", noIcon, noKey, noMark, plain;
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

resource 'CNTL' (CNTL_PREF_PROMPT_COLOR) {
	{ 0, 0, 19, 150 },
	popupTitleLeftJust,
	visible,
	0,
	MENU_PROMPT_COLOR,
	popupMenuProc,
	0,
	""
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

/*
 * What AppleScript may say to us: "do script". Kept at the end, as this header
 * redefines "reserved".
 */
#include "AEUserTermTypes.r"

resource 'aete' (0, purgeable) {
	0x01, 0x00, english, roman,
	{
		"ArLeeTermy Suite", "Running ArLeeTermy's commands", 'ArLT', 1, 1,
		{
			"do script", "Run a command and get back what it prints",
			'misc', 'dosc',
			'TEXT', "what the command printed",
			replyOptional, singleItem, notEnumerated, notTightBindingFunction,
			enumsAreConstants, enumListCanRepeat, replyIsValue, reserved,
			reserved, reserved, reserved, reserved, verbEvent, reserved, reserved, reserved,
			'TEXT', "a command, or the answer to its question; one to a line",
			directParamRequired, singleItem, notEnumerated, changesState,
			enumsAreConstants, enumListCanRepeat, directParamIsValue, notDirectParamIsTarget,
			reserved, reserved, reserved, reserved, reserved, reserved, reserved, reserved,
			{ }
		},
		{ },
		{ },
		{ }
	}
};
