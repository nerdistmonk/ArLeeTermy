#include "termy.h"
#include "console.h"
#include "shell.h"

#include <Scrap.h>

#include <ctype.h>
#include <stdio.h>

static void print(const char* s)
{
	terminal_write(s, strlen(s));
}

// the line editor ends lines with '\n'; the terminal wants "\r\n"
static void echo(const char* s, size_t len)
{
	if (len == 1 && s[0] == '\n') terminal_write("\r\n", 2);
	else terminal_write(s, len);
}

static void prompt(void)
{
	char name[64];
	place_name(&con.place, name, sizeof(name));
	print(name);
	print("> ");
}

static void go(char* where)
{
	// quotes are not needed, but are taken off
	size_t len = strlen(where);
	if (len >= 2 && where[0] == '"' && where[len - 1] == '"')
	{
		where[len - 1] = '\0';
		where++;
	}

	int result = place_go(&con.place, where);
	if (result == PLACE_OK) return;

	print(where);
	print(result == PLACE_NOT_FOLDER ? ": not a folder\r\n" : ": not found\r\n");
}

static void path(void)
{
	char full[1024];

	if (!place_path(&con.place, full, sizeof(full)))
	{
		print("path: too long, or the folder is gone\r\n");
		return;
	}

	print(full);
	print("\r\n");

	if (ZeroScrap() != noErr || PutScrap((long)strlen(full), 'TEXT', full) != noErr)
		print("path: could not copy to the clipboard\r\n");
}

// splits off the first word; commands ignore capitals
static void run(char* command)
{
	while (*command == ' ' || *command == '\t') command++;

	char* end = command + strlen(command);
	while (end > command && (end[-1] == ' ' || end[-1] == '\t')) *--end = '\0';
	if (*command == '\0') return;

	char* argument = command;
	while (*argument != '\0' && *argument != ' ' && *argument != '\t')
	{
		*argument = (char)tolower((unsigned char)*argument);
		argument++;
	}
	if (*argument != '\0') *argument++ = '\0';
	while (*argument == ' ' || *argument == '\t') argument++;

	if (strcmp(command, "go") == 0) go(argument);
	else if (strcmp(command, "path") == 0) path();
	else
	{
		print(command);
		print(": no such command\r\n");
	}
}

void shell_start(void)
{
	// a new window's place is all zeroes: the Desktop
	prompt();
}

void shell_input(const char* s, size_t len)
{
	for (size_t i = 0; i < len; i++)
	{
		int result;

		if (s[i] == 0x03)
		{
			con.line.len = 0;
			con.line.escape = 0;
			print("^C\r\n");
			prompt();
			continue;
		}

		result = termy_line_key(&con.line, (unsigned char)s[i], echo);
		if (result == TERMY_LINE_DONE)
		{
			con.line.text[con.line.len - 1] = '\0';
			run(con.line.text);
			con.line.len = 0;
			prompt();
		}
	}
}
