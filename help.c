#include "termy.h"
#include "console.h"
#include "help.h"

#include <stdio.h>
#include <strings.h>

enum section { AROUND, FILES, OTHER, SECTIONS };

static const char* const headings[SECTIONS] = { "Getting around", "Files", "Other" };

// "usage" has a line for each way of typing the command: it, a tab, what it does
static const struct topic
{
	enum section section;
	const char* name;
	const char* brief; // fits half a line of the list
	const char* about;
	const char* usage;
} topics[] = {
	{ AROUND, "go", "move to a folder",
		"Moves to a folder or disk. The prompt shows where you are.",
		"go Games\tinto a folder here, or a disk\n"
		"go ..\tup one folder\n"
		"go\tback to the Desktop\n"
		"go Disk:Games\tstraight to a full path\n" },
	{ AROUND, "path", "show where you are",
		"Shows the full path of the folder you are in, and copies it to the Clipboard.",
		"path\t\n" },
	{ AROUND, "dex", "list a folder",
		"Lists what is in a folder, with kind, size, date and time.\n"
		"# marks a locked item, * a hidden one.",
		"dex\tthe folder you are in\n"
		"dex Games\tanother folder, without going there\n" },
	{ AROUND, "hide", "show or hide hidden files",
		"Switches hidden files between shown and hidden. They start hidden.",
		"hide\t\n" },
	{ AROUND, "start", "open something",
		"Opens a file, program or folder, like a double-click.",
		"start SimpleText\topens it\n"
		"finder Games\tthe same thing by another name\n" },
	{ AROUND, "control", "open Control Panels",
		"Opens the Control Panels folder in the Finder.",
		"control\t\n" },
	{ AROUND, "find", "search for a name",
		"Lists everything with the words in its name, here and in the folders inside.\n"
		"From the Desktop it searches every disk. Command-period stops it.",
		"find holiday\t\n" },

	{ FILES, "file", "make a new file",
		"Makes an empty file here: a SimpleText document, or a Termy script if the\n"
		"name ends in .sarge. Nothing is ever replaced.",
		"file Notes\t\n" },
	{ FILES, "folder", "make a new folder",
		"Makes a new folder here.",
		"folder Games\t\n" },
	{ FILES, "select", "pick a file or folder",
		"Picks one thing for rename, move, copy, alias, trash, destroy, lock, type,\n"
		"bless, saveme, mem, ask, tell and push. It shows in the prompt and stays picked as you move.",
		"select Notes\tpicks it\n"
		"select\tlets go\n" },
	{ FILES, "rename", "rename the selection",
		"Gives the selected item a new name: up to 31 characters, no colons.",
		"rename Old Notes\t\n" },
	{ FILES, "move", "move the selection",
		"Moves the selected item. If the name is taken there, it asks, and the old\n"
		"one goes to the Trash.",
		"move\tto the folder you are in\n"
		"move Games\tto another folder\n" },
	{ FILES, "copy", "copy the selection",
		"Copies the selected item, a folder with everything in it. If the name is\n"
		"taken there, it asks, and the old one goes to the Trash.",
		"copy\tinto the folder you are in\n"
		"copy Games\tinto another folder\n" },
	{ FILES, "xerox", "copy everything here",
		"Copies everything in this folder, hidden items too, after a y/n. Alone, it\n"
		"makes copies beside them. Elsewhere, what is already there is skipped.",
		"xerox\t\n"
		"xerox Backup\t\n" },
	{ FILES, "alias", "make an alias of it",
		"Makes an alias of the selected item, named as the Finder would.",
		"alias\tin the folder you are in\n"
		"alias Games\tin another folder\n" },
	{ FILES, "trash", "trash, or empty the Trash",
		"Puts the selected item in the Trash, asking first about a folder with things\n"
		"in it. With nothing selected it offers to empty the Trash.",
		"trash\t\n" },
	{ FILES, "destroy", "delete for good",
		"Removes the selected item without the Trash. There is no getting it back, so\n"
		"you must type yes. Nothing happens if a file in it is locked.",
		"destroy\t\n" },
	{ FILES, "lock", "lock or unlock a file",
		"Locks a file against changes, or unlocks a locked one.",
		"lock Notes\t\n"
		"lock\tthe selected file\n" },
	{ FILES, "type", "a file's type codes",
		"Shows or changes the type and creator codes that say what a file is and\n"
		"which program opens it.",
		"type\tlists common codes, and the selection's\n"
		"type 1\tgives the selection the first one listed\n"
		"type TEXT ttxt\tgives it those codes\n"
		"type Letter\tcopies the codes of another file\n"
		"type 1 Notes\twith nothing selected, names the file\n" },
	{ FILES, "bless", "set codes from the name",
		"Gives the selected file the codes its ending calls for (.txt, .jpg, .sit and\n"
		"so on), so the right program opens it. Asks first about a program.",
		"bless\t\n" },
	{ FILES, "saveme", "rescue a damaged file",
		"Saves what it can of the selected file into new files beside it: the text,\n"
		"and the resources still whole. No promises. The original is not changed.",
		"saveme\t\n" },
	{ FILES, "ask", "show a text file",
		"Shows what is in the selected text file. Command-period stops a long one.",
		"ask\t\n" },
	{ FILES, "tell", "add a line to a text file",
		"Adds a line at the end of the selected text file.",
		"tell Buy milk\tadds that line\n"
		"tell\tadds a blank line\n" },
	{ FILES, "push", "replace a file's text",
		"Replaces everything in the selected text file, asking first if it has any.",
		"push New list\tthe file now holds just that\n"
		"push\tempties it\n" },

	{ OTHER, "4+4", "do a sum",
		"Type a sum and press Return. It takes + - * / brackets and decimals.",
		"(2+3)*4\t\n"
		"calc 10/4\twith calc in front, if you like\n" },
	{ OTHER, "answer", "wait for a call",
		"Waits for another Mac to call, under a red bar. You both use the window;\n"
		"the caller can't destroy, clean, empty the Trash or start anything. Set your\n"
		"number and security question in Preferences > Calling... first.",
		"answer\t\n" },
	{ OTHER, "dial", "call another Mac",
		"Calls a number saved with \"rolodex\", then asks its security question. What\n"
		"you type runs on that Mac. Control-C gives up while it is busy.",
		"dial 555-0199\t\n" },
	{ OTHER, "hangup", "end a call",
		"Ends the call. On the answering Mac it then waits for the next; a second\n"
		"\"hangup\" stops waiting.",
		"hangup\t\n" },
	{ OTHER, "telex", "send a file to another Mac",
		"Sends the selected file to a Mac waiting with \"answer\", into a Telex folder\n"
		"on its Desktop. During a call, plain \"telex\" sends the answering Mac's\n"
		"selected file to the caller.",
		"telex 555-0199\t\n"
		"telex\tduring a call\n" },
	{ OTHER, "spike", "close the other Mac's Termy",
		"Makes ArLeeTermy quit on a Mac waiting with \"answer\", after its security\n"
		"question, so it takes no more calls. During a call, plain \"spike\" does it.",
		"spike 555-0199\t\n"
		"spike\tduring a call\n" },
	{ OTHER, "ping", "is a machine there?",
		"Asks a machine for an echo once a second until you press q, then says how\n"
		"many came back. Takes an IP address, or a number from the rolodex.",
		"ping 10.0.0.5\t\n"
		"ping 555-0199\t\n" },
	{ OTHER, "sarge", "write a script",
		"A file ending in .sarge holds commands, one to a line, between $sarge and\n"
		"$end. \"start\" or a double-click runs it. Lines starting # are notes.\n"
		"$y $n $yes $e $q $1 answer a question, $say shows text, $pause waits for\n"
		"Return, $wait 5 waits, $beep beeps, $stop stops at the next failure.",
		"start tidy.sarge\t\n" },
	{ OTHER, "clock", "a big clock",
		"Fills the window with a clock and the date until you press q.",
		"clock\t\n" },
	{ OTHER, "clean", "tidy up and restart",
		"Empties the Trash, rebuilds the Desktop, tidies memory and restarts, after a\n"
		"y/n. Get Info comments are lost. Quit other programs first.",
		"clean\t\n" },
	{ OTHER, "pray", "fix a lost program",
		"Tells the disk about a program and its icons again, for \"application could\n"
		"not be found\" or a blank icon. Changes nothing in the program.",
		"pray\tthe selected program\n"
		"pray SimpleText\t\n" },
	{ OTHER, "mem", "set a program's memory",
		"Shows how much memory a program opens with, then asks for a new size in MB,\n"
		"1 to 512. Return leaves it. The program must not be running.",
		"mem SimpleText\t\n"
		"mem\tthe selected program\n" },
	{ OTHER, "depth", "colors or grays",
		"Lists what the screen can show. Type a number to switch, or Return to leave it.",
		"depth\t\n" },
	{ OTHER, "resolution", "screen size",
		"Lists the screen's sizes. Type a number, then y to keep it; otherwise it goes\n"
		"back after 10 seconds. Needs System 7.5 or Apple's Display Manager.",
		"resolution\t\n" },
	{ OTHER, "rolodex", "numbers to dial",
		"Asks for a 7-digit number, then the IP address to go with it, and saves\n"
		"them. Give a number it already has to delete it.",
		"rolodex\t\n"
		"rolodex 555-0199\twithout being asked for the number\n" },
	{ OTHER, "proc", "running programs",
		"Lists the running programs and the memory each uses.\n"
		"Arrows choose one, e asks it to quit (after checking with you), q leaves.",
		"proc\t\n" },
	{ OTHER, "away", "hide the screen",
		"Covers the screen with a drifting clock. With a 4 digit code set in File >\n"
		"Preferences, only the code brings the Mac back; without one, any key does.\n"
		"It keeps out the nosy, but a restart gets past it.",
		"away\t\n" },
	{ OTHER, "info", "about this Mac",
		"Shows the model, System, processor, memory, disk and screen.\n"
		"e adds more, including the network address; q leaves.",
		"info\t\n" },
	{ OTHER, "date", "date and time",
		"Shows the date and time.",
		"date\t\n" },
	{ OTHER, "clear", "wipe the window",
		"Wipes the window, along with the text scrolled off the top.",
		"clear\t\n" },
	{ OTHER, "shutdown", "shut the Mac down",
		"Shuts the Mac down at once, without asking. Programs with unsaved work\n"
		"still ask to save.",
		"shutdown\t\n" },
	{ OTHER, "restart", "restart the Mac",
		"Restarts the Mac at once, without asking. Programs with unsaved work\n"
		"still ask to save.",
		"restart\t\n" },
	{ OTHER, "help", "this list",
		"Lists the commands, or explains one.",
		"help\t\n"
		"help mem\t\n" },
};

#define TOPICS (sizeof(topics) / sizeof(topics[0]))

static void print(const char* s)
{
	terminal_write(s, strlen(s));
}

// the terminal wants "\r\n" at the end of a line
static void print_lines(const char* text)
{
	for (;;)
	{
		size_t len = strcspn(text, "\n");
		terminal_write(text, len);
		print("\r\n");
		if (text[len] == '\0' || text[len + 1] == '\0') return;
		text += len + 1;
	}
}

static void print_command(const char* name)
{
	print(name_style(NAME_PROGRAM));
	print(name);
	print("\033[0m");
}

static void pad(size_t used, size_t width)
{
	while (used++ < width) print(" ");
}

// two commands to a line, so that the list fits on the screen
static void list(void)
{
	for (int section = 0; section < SECTIONS; section++)
	{
		print(name_style(NAME_FOLDER));
		print(headings[section]);
		print("\033[0m\r\n");

		int column = 0;
		for (size_t i = 0; i < TOPICS; i++)
		{
			const struct topic* t = &topics[i];
			if ((int)t->section != section) continue;

			print("  ");
			print_command(t->name);
			pad(strlen(t->name), 11);
			print(t->brief);
			if (column == 0) pad(strlen(t->brief), 27);
			else print("\r\n");
			column = !column;
		}
		if (column != 0) print("\r\n");
	}
	print("For more about one, type help and its name, such as ");
	print_command("help mem");
	print("\r\n");
}

static void explain(const struct topic* t)
{
	print_lines(t->about);

	for (const char* line = t->usage; *line != '\0'; )
	{
		size_t typed = strcspn(line, "\t");
		const char* does = line + typed + 1;
		size_t len = strcspn(does, "\n");

		print("  ");
		print(name_style(NAME_PROGRAM));
		terminal_write(line, typed);
		print("\033[0m");
		if (len > 0) pad(typed, 18);
		terminal_write(does, len);
		print("\r\n");
		line = does + len + 1;
	}
}

void help_show(const char* topic)
{
	if (*topic == '\0')
	{
		list();
		return;
	}

	// other names for the same things
	if (strcasecmp(topic, "finder") == 0) topic = "start";
	if (strcasecmp(topic, "calc") == 0 || strcasecmp(topic, "sum") == 0) topic = "4+4";

	for (size_t i = 0; i < TOPICS; i++)
	{
		if (strcasecmp(topic, topics[i].name) != 0) continue;
		explain(&topics[i]);
		return;
	}
	print(topic);
	print(": no such command\r\n");
}
