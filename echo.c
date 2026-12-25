/* Placeholder until there is a shell: shows what is typed. */

#include "termy.h"
#include "console.h"
#include "shell.h"

void shell_input(const char* s, size_t len)
{
	for (size_t i = 0; i < len; i++)
	{
		if (s[i] == '\r')
			vterm_input_write(con.vterm, "\r\n", 2);
		else if (s[i] == '\b' || s[i] == 0x7f)
			vterm_input_write(con.vterm, "\b \b", 3);
		else
			terminal_write(&s[i], 1);
	}
}
