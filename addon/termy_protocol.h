/*
 * The Apple events ArLeeTermy and a connected program send each other.
 * Text is Mac Roman, the escape sequences of an ANSI terminal included.
 */

#pragma once

#define TERMY_EVENT_CLASS 'ArLT' // also ArLeeTermy's creator code

/* program -> ArLeeTermy */

// keyDirectObject: window title. keyTermyProgram: the sender's PSN.
// The reply's keyDirectObject is the new window's number.
#define TERMY_EVENT_OPEN  'open'
// keyDirectObject: text, at most TERMY_CHUNK bytes. keyTermyWindow.
#define TERMY_EVENT_TEXT  'text'
// keyTermyWindow. The program has finished.
#define TERMY_EVENT_DONE  'done'

/* ArLeeTermy -> program */

// keyDirectObject: what was typed or pasted
#define TERMY_EVENT_KEYS  'keys'
// the window was closed, or ArLeeTermy is quitting
#define TERMY_EVENT_GONE  'gone'

#define keyTermyProgram   'psn '
#define keyTermyWindow    'wind'

#define TERMY_CHUNK       4096

// the reply to an event for a window that is not there
#define TERMY_NO_WINDOW   (-1728) // errAENoSuchObject
