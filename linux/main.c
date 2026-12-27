/*
 * ccs: calls a Mac running ArLeeTermy's "answer" from a Linux terminal. It looks
 * at your files to send them, and adds the ones it receives, but never changes,
 * moves or removes any.
 */

#include "files.h"
#include "phone.h"
#include "ping.h"
#include "rolodex.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define LINE_MAX_BYTES 4096

static volatile sig_atomic_t interrupted;
static int quitting;
static char selection[PATH_MAX]; // empty when nothing is selected

enum { ASK_NOTHING, ASK_CARD_NUMBER, ASK_CARD_ADDRESS, ASK_CARD_DELETE, ASK_OWN_NUMBER };
static int asking;
static char card_number[CALL_DIGITS];
static char waiting[LINE_MAX_BYTES]; // the command to run once our number is known

static void on_interrupt(int signal_number)
{
	(void)signal_number;
	interrupted = 1;
}

// a name with anything that could upset the terminal taken out
static void print_safe(const char* s)
{
	for (; *s != '\0'; s++)
		putchar((unsigned char)*s < ' ' || *s == 127 ? '?' : *s);
}

static const char* base_name(const char* path)
{
	const char* slash = strrchr(path, '/');
	return slash == NULL || slash[1] == '\0' ? path : slash + 1;
}

static void prompt(void)
{
	char here[PATH_MAX];
	const char* home = getenv("HOME");

	if (getcwd(here, sizeof(here)) == NULL) strcpy(here, "?");
	printf("ccs ");
	print_safe(home != NULL && strcmp(here, home) == 0 ? "~" : base_name(here));
	if (selection[0] != '\0')
	{
		printf(" [");
		print_safe(base_name(selection));
		putchar(']');
	}
	printf("> ");
	fflush(stdout);
}

/* files */

// quotes are not needed, but are taken off; "~" means home
static void expand(char* to, size_t room, const char* typed)
{
	size_t len = strlen(typed);
	const char* home = getenv("HOME");

	if (len >= 2 && typed[0] == '"' && typed[len - 1] == '"')
	{
		typed++;
		len -= 2;
	}
	if (len > 0 && typed[0] == '~' && (len == 1 || typed[1] == '/') && home != NULL)
		snprintf(to, room, "%s%.*s", home, (int)len - 1, typed + 1);
	else snprintf(to, room, "%.*s", (int)len, typed);
}

static void go(const char* typed)
{
	char where[PATH_MAX];
	const char* home = getenv("HOME");

	expand(where, sizeof(where), *typed != '\0' || home == NULL ? typed : home);
	if (chdir(where) != 0) printf("%s: %s\n", where, strerror(errno));
}

static int shown(const struct dirent* entry)
{
	return entry->d_name[0] != '.';
}

static int by_name(const struct dirent** a, const struct dirent** b)
{
	return strcasecmp((*a)->d_name, (*b)->d_name);
}

static void dex(const char* typed)
{
	char where[PATH_MAX];
	struct dirent** entries;

	expand(where, sizeof(where), *typed != '\0' ? typed : ".");
	int count = scandir(where, &entries, shown, by_name);
	if (count < 0)
	{
		printf("%s: %s\n", where, strerror(errno));
		return;
	}

	for (int i = 0; i < count; i++)
	{
		char path[PATH_MAX + 256], size[24] = "-", when[32] = "";
		const char* name = entries[i]->d_name;
		struct stat info;

		snprintf(path, sizeof(path), "%s/%s", where, name);
		if (lstat(path, &info) == 0)
		{
			unsigned long long bytes = (unsigned long long)info.st_size;
			if (!S_ISREG(info.st_mode)) ;
			else if (bytes < 1024) snprintf(size, sizeof(size), "%llu", bytes);
			else if (bytes < 1024 * 1024) snprintf(size, sizeof(size), "%lluK", (bytes + 1023) / 1024);
			else snprintf(size, sizeof(size), "%.1fMB", (double)bytes / (1024 * 1024));
			strftime(when, sizeof(when), "%Y-%m-%d %H:%M", localtime(&info.st_mtime));
		}
		else memset(&info, 0, sizeof(info));

		print_safe(name);
		size_t len = strlen(name);
		printf("%*s %-6s %8s  %s\n", len < 31 ? (int)(31 - len) : 0, "",
				S_ISDIR(info.st_mode) ? "Folder" : S_ISLNK(info.st_mode) ? "Link" : "File", size, when);
		free(entries[i]);
	}
	free(entries);
}

static void select_item(const char* typed)
{
	char path[PATH_MAX], full[PATH_MAX];

	if (*typed == '\0')
	{
		if (selection[0] == '\0')
		{
			printf("Nothing is selected\n");
			return;
		}
		printf("Let go of ");
		print_safe(base_name(selection));
		putchar('\n');
		selection[0] = '\0';
		return;
	}
	expand(path, sizeof(path), typed);
	if (realpath(path, full) == NULL) printf("%s: not found\n", path);
	else strcpy(selection, full);
}

/* what is kept between runs */

static int settings_path(char* path, size_t room, const char* file)
{
	const char* base = getenv("XDG_CONFIG_HOME");
	const char* home = getenv("HOME");
	char dir[PATH_MAX];

	if (base != NULL && *base == '/') snprintf(dir, sizeof(dir), "%s", base);
	else if (home != NULL) snprintf(dir, sizeof(dir), "%s/.config", home);
	else return 0;

	mkdir(dir, 0700);
	snprintf(path, room, "%s/ccs", dir);
	mkdir(path, 0700);
	snprintf(path, room, "%s/ccs/%s", dir, file);
	return 1;
}

static size_t read_setting(const char* file, char* text, size_t room)
{
	char path[PATH_MAX + 32];
	if (!settings_path(path, sizeof(path), file)) return 0;

	FILE* f = fopen(path, "rb");
	if (f == NULL) return 0;
	size_t len = fread(text, 1, room, f);
	fclose(f);
	return len;
}

static void write_setting(const char* file, const char* text, size_t len)
{
	char path[PATH_MAX + 32];
	FILE* f = settings_path(path, sizeof(path), file) ? fopen(path, "wb") : NULL;
	int ok = f != NULL && fwrite(text, 1, len, f) == len;

	if (f != NULL && fclose(f) != 0) ok = 0;
	if (!ok) printf("Could not save %s: %s\n", file, strerror(errno));
}

static void load_rolodex(struct rolodex* r)
{
	char text[ROLODEX_TEXT];
	rolodex_read(r, text, read_setting("rolodex", text, sizeof(text)));
}

static void save_rolodex(const struct rolodex* r)
{
	char text[ROLODEX_TEXT];
	write_setting("rolodex", text, rolodex_write(r, text));
}

static int own_number(char digits[CALL_DIGITS])
{
	char text[32];
	size_t len = read_setting("number", text, sizeof(text) - 1);

	while (len > 0 && isspace((unsigned char)text[len - 1])) len--;
	text[len] = '\0';
	return call_number(text, digits);
}

/* the rolodex */

static void print_card(const struct card* c)
{
	printf("%.3s-%.4s at %u.%u.%u.%u", c->number, c->number + 3, c->address[0], c->address[1],
			c->address[2], c->address[3]);
}

static void take_card_number(const char* reply)
{
	struct rolodex r;

	if (*reply == '\0') printf("Left alone\n");
	else if (!call_number(reply, card_number))
		printf("rolodex: a number has 7 digits, like 555-0199\n");
	else
	{
		load_rolodex(&r);
		int at = rolodex_find(&r, card_number);
		if (at >= 0)
		{
			print_card(&r.cards[at]);
			printf(" is in the rolodex. Delete it? (y/n) ");
			asking = ASK_CARD_DELETE;
		}
		else
		{
			printf("IP address: ");
			asking = ASK_CARD_ADDRESS;
		}
	}
}

static void take_card_address(const char* reply)
{
	struct rolodex r;
	struct card card;

	if (*reply == '\0') printf("Left alone\n");
	else if (!rolodex_address(reply, card.address))
		printf("rolodex: an address looks like 192.168.1.20\n");
	else
	{
		memcpy(card.number, card_number, CALL_DIGITS);
		load_rolodex(&r);
		if (!rolodex_add(&r, &card)) printf("rolodex: it is full\n");
		else
		{
			save_rolodex(&r);
			printf("Saved ");
			print_card(&card);
			putchar('\n');
		}
	}
}

static void delete_card(const char* reply)
{
	struct rolodex r;

	if (strcasecmp(reply, "y") != 0 && strcasecmp(reply, "yes") != 0)
	{
		printf("Left alone\n");
		return;
	}
	load_rolodex(&r);
	rolodex_remove(&r, rolodex_find(&r, card_number));
	save_rolodex(&r);
	printf("Deleted\n");
}

/* calling */

// the address for a number in the rolodex; says why if there is none
static int look_up(const char* command, const char* typed, char digits[CALL_DIGITS],
		unsigned char address[4])
{
	struct rolodex r;

	if (!call_number(typed, digits))
	{
		printf("%s: a number has 7 digits, like 555-0199\n", command);
		return 0;
	}
	load_rolodex(&r);
	int at = rolodex_find(&r, digits);
	if (at < 0)
	{
		printf("%s: that number isn't in the rolodex\n", command);
		return 0;
	}
	memcpy(address, r.cards[at].address, 4);
	return 1;
}

static void call_up(const char* command, const char* typed, enum errand errand, const char* file,
		const char* line)
{
	char digits[CALL_DIGITS], own[CALL_DIGITS];
	unsigned char address[4];

	if (!look_up(command, typed, digits, address)) return;
	if (!own_number(own))
	{
		snprintf(waiting, sizeof(waiting), "%s", line);
		printf("Your own number, which the Mac is shown (like 555-0100): ");
		asking = ASK_OWN_NUMBER;
		return;
	}
	phone_dial(digits, own, address, errand, file);
}

// "telex 555-0199" sends the selection; "telex File 555-0199" sends that file
static void telex(char* argument, const char* line)
{
	char digits[CALL_DIGITS], path[PATH_MAX];
	char* number = argument;

	if (*argument == '\0')
	{
		printf("telex: to what number? Like telex 555-0199\n");
		return;
	}
	if (!call_number(argument, digits))
	{
		number = strrchr(argument, ' ');
		if (number == NULL)
		{
			printf("telex: to what number? Like telex notes.txt 555-0199\n");
			return;
		}
		*number++ = '\0';
		while (number - 1 > argument && number[-2] == ' ') *(--number - 1) = '\0';
		expand(path, sizeof(path), argument);
	}
	else if (selection[0] == '\0')
	{
		printf("telex: \"select\" something first\n");
		return;
	}
	else strcpy(path, selection);

	call_up("telex", number, ERRAND_TELEX, path, line);
}

static void ping(const char* typed)
{
	unsigned char address[4];
	char digits[CALL_DIGITS];

	if (rolodex_address(typed, address)) ping_run(address, &interrupted);
	else if (!call_number(typed, digits))
		printf("ping: what? Like ping 555-0199 or ping 10.0.0.5\n");
	else if (look_up("ping", typed, digits, address)) ping_run(address, &interrupted);
}

static void help(void)
{
	printf("go Folder          change folder (\"go\" alone: home)\n"
			"dex [Folder]       list files\n"
			"select File        pick a file for telex (\"select\" alone lets go)\n"
			"path               show where you are\n"
			"rolodex [number]   save or delete a number\n"
			"dial number        call a Mac; what you then type runs there\n"
			"hangup             end the call\n"
			"telex [File] number  send a file, or the selection\n"
			"telex [File]       during a call: send File, or fetch the Mac's selection\n"
			"spike number       close the other Mac's Termy\n"
			"ping number|IP     is a machine there? q stops\n"
			"clear, quit\n");
}

// commands of Termy's that change files, which ccs never does
static int changes_files(const char* command)
{
	static const char* const list[] = { "copy", "xerox", "move", "rename", "destroy", "trash",
		"clean", "alias", "folder", "file", "bless", "type", "lock", "push", "saveme" };

	for (size_t i = 0; i < sizeof(list) / sizeof(list[0]); i++)
		if (strcmp(command, list[i]) == 0) return 1;
	return 0;
}

// splits off the first word, lower-cased, and returns the rest
static char* split(char* command)
{
	char* end = command;

	while (*end != '\0' && *end != ' ')
	{
		*end = (char)tolower((unsigned char)*end);
		end++;
	}
	if (*end != '\0') *end++ = '\0';
	while (*end == ' ') end++;
	return end;
}

// a command typed when there is no call
static void run(char* line)
{
	char whole[LINE_MAX_BYTES];
	snprintf(whole, sizeof(whole), "%s", line);
	char* argument = split(line);
	char path[PATH_MAX];

	if (*line == '\0') return;
	if (strcmp(line, "go") == 0) go(argument);
	else if (strcmp(line, "dex") == 0) dex(argument);
	else if (strcmp(line, "select") == 0) select_item(argument);
	else if (strcmp(line, "path") == 0)
	{
		if (getcwd(path, sizeof(path)) != NULL)
		{
			print_safe(path);
			putchar('\n');
		}
	}
	else if (strcmp(line, "rolodex") == 0)
	{
		if (*argument != '\0') take_card_number(argument);
		else
		{
			printf("Phone number: ");
			asking = ASK_CARD_NUMBER;
		}
	}
	else if (strcmp(line, "dial") == 0) call_up("dial", argument, ERRAND_NONE, NULL, whole);
	else if (strcmp(line, "telex") == 0) telex(argument, whole);
	else if (strcmp(line, "spike") == 0) call_up("spike", argument, ERRAND_SPIKE, NULL, whole);
	else if (strcmp(line, "ping") == 0) ping(argument);
	else if (strcmp(line, "hangup") == 0) printf("hangup: there is no call\n");
	else if (strcmp(line, "help") == 0) help();
	else if (strcmp(line, "clear") == 0) printf("\033[H\033[2J\033[3J");
	else if (strcmp(line, "quit") == 0 || strcmp(line, "exit") == 0) quitting = 1;
	else if (changes_files(line)) printf("%s: ccs never changes your files\n", line);
	else
	{
		print_safe(line);
		printf(": no such command\n");
	}
}

static void take_reply(char* reply)
{
	int question = asking;
	asking = ASK_NOTHING;

	if (question == ASK_CARD_NUMBER) take_card_number(reply);
	else if (question == ASK_CARD_ADDRESS) take_card_address(reply);
	else if (question == ASK_CARD_DELETE) delete_card(reply);
	else
	{
		char digits[CALL_DIGITS];
		if (*reply == '\0') printf("Left alone\n");
		else if (!call_number(reply, digits)) printf("A number has 7 digits, like 555-0100\n");
		else
		{
			write_setting("number", reply, strlen(reply));
			run(waiting);
		}
	}
}

// one typed line, with arrow keys and the like taken out
static void take_line(char* line)
{
	char* to = line;
	for (const char* from = line; *from != '\0'; from++)
	{
		if (*from == 0x1b)
		{
			if (from[1] == '[' || from[1] == 'O')
				for (from += 2; *from != '\0' && (*from < 0x40 || *from > 0x7e); from++)
					;
			if (*from == '\0') break;
		}
		else if (*from == '\t') *to++ = ' ';
		else if ((unsigned char)*from >= ' ' && *from != 127) *to++ = *from;
	}
	*to = '\0';

	if (phone_busy())
	{
		char copy[LINE_MAX_BYTES];
		snprintf(copy, sizeof(copy), "%s", line);
		char* argument = split(copy);
		if (strcmp(copy, "telex") == 0 && *argument != '\0')
		{
			char path[PATH_MAX];
			expand(path, sizeof(path), argument);
			phone_send(path);
		}
		else phone_line(line);
		return;
	}

	while (*line == ' ') line++;
	for (char* end = line + strlen(line); end > line && end[-1] == ' ';) *--end = '\0';
	if (asking != ASK_NOTHING) take_reply(line);
	else run(line);
}

int main(void)
{
	static char typed[LINE_MAX_BYTES];
	size_t len = 0;
	struct sigaction action = { .sa_handler = on_interrupt };

	if (!files_start())
	{
		fprintf(stderr, "ccs: this system can't convert Mac Roman text (iconv \"MACINTOSH\")\n");
		return 1;
	}
	sigaction(SIGINT, &action, NULL);
	signal(SIGPIPE, SIG_IGN);

	printf("ccs: \"help\" lists the commands\n");
	prompt();
	while (!quitting)
	{
		struct pollfd fds[2] = { { .fd = STDIN_FILENO, .events = POLLIN } };
		fds[1].fd = phone_fd(&fds[1].events);
		int busy = phone_busy();

		int ready = poll(fds, 2, busy ? 1000 : -1);
		if (ready < 0 && errno != EINTR) break;

		if (interrupted)
		{
			interrupted = 0;
			len = 0;
			if (busy)
			{
				phone_interrupt();
				if (!phone_busy()) prompt();
			}
			else
			{
				asking = ASK_NOTHING;
				putchar('\n');
				prompt();
			}
		}
		else if (ready >= 0)
		{
			phone_work(fds[1].revents);
			if (busy && !phone_busy()) prompt();

			if (fds[0].revents != 0)
			{
				ssize_t n = read(STDIN_FILENO, typed + len, sizeof(typed) - 1 - len);
				if (n <= 0) break;
				len += (size_t)n;

				char* end;
				while (!quitting && (end = memchr(typed, '\n', len)) != NULL)
				{
					*end = '\0';
					take_line(typed);
					// during a call the prompt comes from the Mac
					if (!quitting && !phone_busy() && asking == ASK_NOTHING) prompt();
					fflush(stdout);
					len -= (size_t)(end + 1 - typed);
					memmove(typed, end + 1, len);
				}
				// too long to be a command
				if (len >= sizeof(typed) - 1) len = 0;
			}
		}
		fflush(stdout);
	}

	phone_hangup();
	putchar('\n');
	return 0;
}
