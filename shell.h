#pragma once

#include <stddef.h>

struct console;

/* Shows the first prompt in the selected window. */
void shell_start(void);

/* Receives everything typed or pasted into the window. */
void shell_input(const char* s, size_t len);

/*
 * One line from another program: a command, the answer to a question, or keys
 * for "proc". What it prints is also given to "tap". "text" is altered.
 */
void shell_remote(char* text, void (*tap)(const char* s, size_t len));

/*
 * The Tab key at the prompt: finishes the command or name being typed, and
 * pressed again steps on to the next that fits, or back.
 */
void shell_tab(int backwards);

/* The Delete key: wipes what has been typed on the line. */
void shell_wipe_line(void);

/*
 * Call often. Goes back to the old resolution if the new one has not been kept
 * in time.
 */
void shell_idle(void);

/*
 * For scripts: run a command line, answer the question waiting (both alter the
 * text), and show the prompt.
 */
void shell_run(char* command);
void shell_answer(char* reply);
void shell_prompt(void);

/* Is nothing using the selected window, so that a notice can be printed? */
int shell_at_prompt(void);

/* A line typed by someone on a call into the selected window. "text" is altered. */
void shell_caller(char* text);

/* Is a script in any window ready to do more? */
int shell_busy(void);

/* Is the selected window at its prompt with nothing going on? */
int shell_is_idle(void);

/* A window is closing, or with NULL, ArLeeTermy is quitting. */
void shell_closing(struct console* c);
