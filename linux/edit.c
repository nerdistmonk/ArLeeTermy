#include "edit.h"

#include <dirent.h>
#include <limits.h>
#include <locale.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <termios.h>
#include <unistd.h>
#include <wchar.h>

#define LINE_ROOM 4096

static char text[LINE_ROOM];
static size_t length;
static int escape; // how far into an escape sequence
static int parameters; // whether that sequence has any

static struct termios cooked, raw;
static int terminal;

/* where the cursor is */

// cells since the last newline, which may be more than one row of them
static size_t column;

static size_t cells(const char* s, size_t len)
{
	mbstate_t state = { 0 };
	size_t total = 0;

	for (size_t i = 0; i < len;)
	{
		wchar_t c;
		size_t n = mbrtowc(&c, s + i, len - i, &state);
		if (n == 0 || n > len - i)
		{
			// not UTF-8, or not all of it: a byte at a time
			memset(&state, 0, sizeof(state));
			total++;
			i++;
			continue;
		}
		int width = wcwidth(c);
		total += width < 0 ? 1 : (size_t)width;
		i += n;
	}
	return total;
}

// stdout goes through here, so that "column" counts everything shown
static ssize_t track(void* cookie, const char* s, size_t len)
{
	static int sequence;
	size_t from = 0;

	(void)cookie;
	for (size_t i = 0; i <= len; i++)
	{
		unsigned char c = i < len ? (unsigned char)s[i] : 0;
		if (i < len && sequence == 0 && c >= ' ') continue;

		if (sequence == 0) column += cells(s + from, i - from);
		from = i + 1;
		if (i == len) break;

		if (sequence == 1) sequence = c == '[' ? 2 : 0;
		else if (sequence == 2)
		{
			if (c >= 0x40 && c <= 0x7e)
			{
				sequence = 0;
				if (c == 'H') column = 0;
			}
		}
		else if (c == 0x1b) sequence = 1;
		else if (c == '\r' || c == '\n') column = 0;
		else if (c == '\b' && column > 0) column--;
	}

	for (size_t done = 0; done < len;)
	{
		ssize_t n = write(STDOUT_FILENO, s + done, len - done);
		if (n <= 0) return (ssize_t)done;
		done += (size_t)n;
	}
	return (ssize_t)len;
}

static size_t terminal_width(void)
{
	struct winsize size;
	return ioctl(STDOUT_FILENO, TIOCGWINSZ, &size) == 0 && size.ws_col > 0 ? size.ws_col : 80;
}

static void show(const char* s, size_t len)
{
	if (!terminal) return;
	fwrite(s, 1, len, stdout);
	fflush(stdout);
	// a full row leaves the cursor on it; this moves it to the next
	if (column > 0 && column % terminal_width() == 0 && write(STDOUT_FILENO, " \r", 2) != 2) return;
}

// takes the line back to its first "keep" bytes, on the screen too
static void cut(size_t keep)
{
	if (keep >= length) return;

	size_t gone = cells(text + keep, length - keep);
	length = keep;
	if (!terminal) return;

	size_t width = terminal_width();
	size_t to = column > gone ? column - gone : 0;
	size_t up = column / width - to / width;
	if (up > 0) printf("\033[%zuA", up);
	printf("\r");
	if (to % width > 0) printf("\033[%zuC", to % width);
	printf("\033[J");
	fflush(stdout);
	column = to;
}

static void add(const char* s, size_t len)
{
	// one byte is kept for the '\0'
	if (len > sizeof(text) - 1 - length) return;
	memcpy(text + length, s, len);
	length += len;
}

// the start of the last character, which may be several bytes of UTF-8
static size_t last_character(void)
{
	size_t at = length;
	while (at > 0 && (text[--at] & 0xc0) == 0x80)
		;
	return at;
}

/* completion */

static const char* const commands[] = { "clear", "dex", "dial", "go", "help", "path", "ping",
	"quit", "rolodex", "select", "spike", "telex" };

#define NAME_ROOM 256

static struct
{
	int active;
	char (*names)[NAME_ROOM];
	long count, pick;
	size_t start; // where in the line the name goes
} tab;

static void forget_names(void)
{
	free(tab.names);
	tab.names = NULL;
	tab.count = 0;
	tab.active = 0;
}

static void offer(const char* name)
{
	char (*more)[NAME_ROOM] = realloc(tab.names, (size_t)(tab.count + 1) * sizeof(*more));
	if (more == NULL) return;
	tab.names = more;
	snprintf(tab.names[tab.count++], NAME_ROOM, "%s", name);
}

static int by_name(const void* a, const void* b)
{
	return strcasecmp(a, b);
}

// the names in the folder "dir" that start with "typed"
static void offer_files(const char* dir, const char* typed, int folders_only)
{
	DIR* open = opendir(dir);
	if (open == NULL) return;

	struct dirent* entry;
	size_t len = strlen(typed);
	while ((entry = readdir(open)) != NULL)
	{
		const char* name = entry->d_name;
		struct stat info;
		char path[PATH_MAX + 256];
		int odd = 0;

		// hidden ones only once the dot is typed
		if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0 || (name[0] == '.' && typed[0] != '.')
				|| strncasecmp(name, typed, len) != 0)
			continue;
		for (const char* s = name; *s != '\0'; s++)
			if ((unsigned char)*s < ' ' || *s == 127) odd = 1;
		if (odd) continue;

		snprintf(path, sizeof(path), "%s/%s", dir, name);
		if (folders_only && (stat(path, &info) != 0 || !S_ISDIR(info.st_mode))) continue;
		offer(name);
	}
	closedir(open);
	if (tab.count > 1) qsort(tab.names, (size_t)tab.count, sizeof(*tab.names), by_name);
}

// works out from the line what kind of name is wanted, and gathers those that fit
static void gather(enum completing completing)
{
	size_t word = 0;
	text[length] = '\0';

	while (text[word] == ' ') word++;
	size_t end = word + strcspn(text + word, " ");
	if (end == length)
	{
		if (completing != COMPLETE_ALL) return;
		tab.start = word;
		for (size_t i = 0; i < sizeof(commands) / sizeof(commands[0]); i++)
			if (strncasecmp(commands[i], text + word, end - word) == 0) offer(commands[i]);
		return;
	}

	char command[16];
	snprintf(command, sizeof(command), "%.*s", (int)(end - word), text + word);
	int folders = strcasecmp(command, "go") == 0 || strcasecmp(command, "dex") == 0;
	if (strcasecmp(command, "telex") != 0
			&& (completing != COMPLETE_ALL || (!folders && strcasecmp(command, "select") != 0)))
		return;

	size_t argument = end + strspn(text + end, " ");
	if (text[argument] == '"') argument++;

	// only the part after the last slash is finished; the rest says where to look
	size_t start = length;
	while (start > argument && text[start - 1] != '/') start--;

	char dir[PATH_MAX] = ".";
	const char* home = getenv("HOME");
	if (start > argument)
	{
		int len = (int)(start - argument);
		if (text[argument] == '~' && text[argument + 1] == '/' && home != NULL)
			snprintf(dir, sizeof(dir), "%s%.*s", home, len - 1, text + argument + 1);
		else snprintf(dir, sizeof(dir), "%.*s", len, text + argument);
	}
	tab.start = start;
	offer_files(dir, text + start, folders);
}

static void complete(enum completing completing, int backwards)
{
	if (!tab.active)
	{
		forget_names();
		if (completing != COMPLETE_NOTHING) gather(completing);
		tab.pick = backwards ? tab.count - 1 : 0;
	}
	else tab.pick = (tab.pick + (backwards ? tab.count - 1 : 1)) % tab.count;

	if (tab.count == 0)
	{
		show("\a", 1);
		return;
	}
	tab.active = 1;
	cut(tab.start);
	add(tab.names[tab.pick], strlen(tab.names[tab.pick]));
	show(text + tab.start, length - tab.start);
}

/* keys */

int edit_key(unsigned char c, enum completing completing, char** line)
{
	static int done;

	if (done) length = 0;
	done = 0;

	// ESC [ ... or ESC O ...: Shift+Tab is one, arrow keys and the rest do nothing
	if (escape == 1)
	{
		escape = c == '[' || c == 'O' ? 2 : 0;
		parameters = 0;
		if (escape) return EDIT_MORE;
	}
	else if (escape == 2)
	{
		if (c >= 0x40 && c <= 0x7e)
		{
			escape = 0;
			if (c == 'Z' && !parameters) complete(completing, 1);
		}
		else parameters = 1;
		return EDIT_MORE;
	}

	if (c == 0x1b)
	{
		escape = 1;
		return EDIT_MORE;
	}
	if (c == '\t')
	{
		complete(completing, 0);
		return EDIT_MORE;
	}
	forget_names();

	if (c == '\r' || c == '\n')
	{
		show("\n", 1);
		text[length] = '\0';
		done = 1;
		*line = text;
		return EDIT_DONE;
	}
	if (c == '\b' || c == 0x7f) cut(last_character());
	else if (c == 0x15) cut(0); // Control-U
	else if (c == 0x17) // Control-W
	{
		size_t at = length;
		while (at > 0 && text[at - 1] == ' ') at--;
		while (at > 0 && text[at - 1] != ' ') at--;
		cut(at);
	}
	else if (c == 0x04)
	{
		if (length == 0) return EDIT_END;
	}
	else if (c >= ' ' && length < sizeof(text) - 1)
	{
		add((const char*)&c, 1);
		// a character of several bytes is shown once all of it is in
		size_t at = last_character();
		unsigned char first = (unsigned char)text[at];
		size_t whole = first >= 0xf0 ? 4 : first >= 0xe0 ? 3 : first >= 0xc0 ? 2 : 1;
		if (length - at >= whole) show(text + at, length - at);
	}
	return EDIT_MORE;
}

void edit_interrupt(void)
{
	if (terminal)
	{
		fputs("^C", stdout);
		fflush(stdout);
	}
	length = 0;
	escape = 0;
	forget_names();
}

/* the terminal */

static void restore(void)
{
	tcsetattr(STDIN_FILENO, TCSADRAIN, &cooked);
}

static void on_end(int signal_number)
{
	restore();
	signal(signal_number, SIG_DFL);
	raise(signal_number);
}

static void on_continue(int signal_number)
{
	(void)signal_number;
	tcsetattr(STDIN_FILENO, TCSADRAIN, &raw);
}

void edit_start(void)
{
	cookie_io_functions_t functions = { .write = track };

	setlocale(LC_CTYPE, "");
	terminal = tcgetattr(STDIN_FILENO, &cooked) == 0;
	if (!terminal) return;

	FILE* tracked = fopencookie(NULL, "w", functions);
	if (tracked != NULL)
	{
		setvbuf(tracked, NULL, _IOLBF, BUFSIZ);
		stdout = tracked;
	}

	raw = cooked;
	raw.c_lflag &= (tcflag_t)~(ICANON | ECHO | IEXTEN);
	raw.c_cc[VMIN] = 1;
	raw.c_cc[VTIME] = 0;
	tcsetattr(STDIN_FILENO, TCSADRAIN, &raw);
	atexit(restore);
	signal(SIGTERM, on_end);
	signal(SIGHUP, on_end);
	signal(SIGQUIT, on_end);
	signal(SIGCONT, on_continue);
}
