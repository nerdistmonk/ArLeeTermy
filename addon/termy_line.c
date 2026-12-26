#include "termy_line.h"

#define TAB_WIDTH 4

int termy_line_key(struct termy_line* line, unsigned char c, termy_echo echo)
{
	int after_return = line->after_return;
	line->after_return = 0;

	// arrow keys and the like send ESC [ ... or ESC O ..., which are ignored
	if (line->escape == 1)
	{
		line->escape = c == '[' || c == 'O' ? 2 : 0;
		if (line->escape) return TERMY_LINE_MORE;
	}
	else if (line->escape == 2)
	{
		if (c >= 0x40 && c <= 0x7e) line->escape = 0;
		return TERMY_LINE_MORE;
	}

	if (c == 0x1b)
	{
		line->escape = 1;
	}
	else if (c == '\r' || (c == '\n' && !after_return))
	{
		line->after_return = c == '\r';
		line->text[line->len++] = '\n';
		echo("\n", 1);
		return TERMY_LINE_DONE;
	}
	else if (c == '\b' || c == 0x7f)
	{
		if (line->len > 0)
		{
			int width = line->text[--line->len] == '\t' ? TAB_WIDTH : 1;
			while (width--) echo(TERMY_RUBOUT, sizeof(TERMY_RUBOUT) - 1);
		}
	}
	else if (c == 0x04)
	{
		if (line->len == 0) return TERMY_LINE_END;
	}
	// one byte is kept for the '\n'
	else if ((c >= ' ' || c == '\t') && line->len < TERMY_LINE_MAX - 1)
	{
		line->text[line->len++] = (char)c;

		// a tab is shown as fixed spaces so that Backspace can undo it
		if (c == '\t') echo("    ", TAB_WIDTH);
		else echo(&line->text[line->len - 1], 1);
	}

	return TERMY_LINE_MORE;
}
