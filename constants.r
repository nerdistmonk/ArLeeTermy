/* used as both a C and resource file include */

#ifndef TERMY_CONSTANTS_R
#define TERMY_CONSTANTS_R

#define TERMY_VERSION             "1.0"
#define TERMY_LONG_VERSION        "1.0, based on ssheven by cy384"
#define TERMY_VERSION_MAJOR       0x01
#define TERMY_VERSION_MINOR       0x00
#define TERMY_CREATOR             'ArLT'

/* bytes of RAM, used in the SIZE resource */
#define TERMY_PARTITION           4*1024*1024

/* name for the preferences file (pascal string) */
#define PREFERENCES_FILENAME      "\pArLeeTermy Preferences"

/* icon ids; the names are those used by ssheven's icon data */
#define SSHEVEN_APPLICATION_ICON  128
#define SSHEVEN_FILE_ICON         129

/* alert for pre-68020 detected */
#define ALRT_CPU_BAD 132
#define DITL_CPU_BAD 132

/* about window */
#define DLOG_ABOUT 133
#define DITL_ABOUT 133

/* preferences dialog */
#define DLOG_PREFERENCES 140
#define DITL_PREFERENCES 140

/* what "answer" asks of a caller */
#define DLOG_CALLING 141
#define DITL_CALLING 141

#define CNTL_PREF_FG_COLOR  128
#define CNTL_PREF_BG_COLOR  129
#define CNTL_PREF_TERM_TYPE 130
#define CNTL_PREF_FONT_SIZE 131
#define CNTL_PREF_SCROLLBACK 132
#define CNTL_PREF_FOLDER_COLOR 133
#define CNTL_PREF_PROGRAM_COLOR 134
#define CNTL_PREF_ALIAS_COLOR 135
#define CNTL_PREF_PROMPT_COLOR 136

/* menus */
#define MBAR_TERMY     128

#define MENU_APPLE     128
#define MENU_FILE      129
#define MENU_EDIT      130
#define MENU_COLOR     131
#define MENU_TERM_TYPE 132
#define MENU_FONT_SIZE 133
#define MENU_SCROLLBACK 134
#define MENU_PROMPT_COLOR 135

#endif
