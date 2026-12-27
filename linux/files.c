#include "files.h"

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <iconv.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define MAC_EPOCH 2082844800L // 1904 to 1970, in seconds
#define BINARY_HEADER 128

// the UTF-8 for Mac Roman 128 to 255
static char table[128][5];

int files_start(void)
{
	iconv_t convert = iconv_open("UTF-8", "MACINTOSH");
	if (convert == (iconv_t)-1) return 0;

	for (int i = 0; i < 128; i++)
	{
		char byte = (char)(128 + i);
		char* in = &byte;
		char* out = table[i];
		size_t in_left = 1, out_left = sizeof(table[i]) - 1;

		if (iconv(convert, &in, &in_left, &out, &out_left) == (size_t)-1) strcpy(table[i], "?");
		else *out = '\0';
	}
	iconv_close(convert);
	return 1;
}

const char* mac_utf8(unsigned char c)
{
	return table[c - 128];
}

// the length of the UTF-8 character at "s", or 0 if it isn't one
static size_t utf8_length(const unsigned char* s, size_t left)
{
	size_t n = s[0] < 0x80 ? 1 : (s[0] & 0xe0) == 0xc0 ? 2 : (s[0] & 0xf0) == 0xe0 ? 3
			: (s[0] & 0xf8) == 0xf0 ? 4 : 0;

	if (n == 0 || n > left) return 0;
	for (size_t i = 1; i < n; i++)
		if ((s[i] & 0xc0) != 0x80) return 0;
	return n;
}

size_t to_mac(char* to, const char* from, size_t len, int* lost)
{
	size_t out = 0;

	for (size_t i = 0; i < len;)
	{
		size_t n = utf8_length((const unsigned char*)from + i, len - i);
		if (n == 1)
		{
			to[out++] = from[i++];
			continue;
		}

		char found = '?';
		for (int c = 0; n > 1 && c < 128; c++)
			if (strlen(table[c]) == n && memcmp(table[c], from + i, n) == 0)
			{
				found = (char)(128 + c);
				break;
			}
		if (found == '?' && lost != NULL) *lost = 1;
		to[out++] = found;
		i += n > 0 ? n : 1;
	}
	return out;
}

static const char* ending_of(const char* name)
{
	const char* dot = strrchr(name, '.');
	return dot == NULL || dot == name ? "" : dot + 1;
}

// as filetype_by_name() and filetype_common() do it in ../filetype.c
static const struct
{
	const char* endings;
	char codes[9];
} blessings[] = {
	{ "txt text", "TEXTttxt" }, { "sarge", "TEXTArLT" }, { "htm html", "TEXTMOSS" },
	{ "pdf", "PDF CARO" }, { "doc", "W6BNMSWD" }, { "xls", "XLS5XCEL" },
	{ "cwk", "CWWPBOBO" }, { "pict pct", "PICTttxt" }, { "jpg jpeg", "JPEGogle" },
	{ "gif", "GIFfogle" }, { "png", "PNGfogle" }, { "bmp", "BMPfogle" },
	{ "mov", "MooVTVOD" }, { "mpg mpeg", "MPEGTVOD" }, { "aif aiff", "AIFFTVOD" },
	{ "wav", "WAVETVOD" }, { "mp3", "MPG3TVOD" }, { "mid midi", "MidiTVOD" },
	{ "sit", "SIT!SIT!" }, { "zip", "ZIP ZIP " }, { "img", "dImgdCpy" },
};

static int listed(const char* list, const char* ending)
{
	size_t len = strlen(ending);

	while (len > 0 && *list != '\0')
	{
		size_t n = strcspn(list, " ");
		if (n == len && strncasecmp(list, ending, n) == 0) return 1;
		list += n;
		list += strspn(list, " ");
	}
	return 0;
}

// the files whose line endings and accented letters are converted
static int is_text(const char* name)
{
	return listed("txt text sarge htm html", ending_of(name));
}

static uint32_t get(const uint8_t* from, int bytes)
{
	uint32_t value = 0;
	while (bytes-- > 0) value = value << 8 | *from++;
	return value;
}

static void put(uint8_t* to, uint32_t value, int bytes)
{
	while (bytes-- > 0) *to++ = (uint8_t)(value >> (8 * bytes));
}

// CRC-16/XMODEM, as MacBinary II uses
static uint16_t crc16(const uint8_t* data, size_t len)
{
	uint16_t crc = 0;

	while (len-- > 0)
	{
		crc ^= (uint16_t)(*data++ << 8);
		for (int i = 0; i < 8; i++)
			crc = (uint16_t)(crc & 0x8000 ? (crc << 1) ^ 0x1021 : crc << 1);
	}
	return crc;
}

static size_t padded(size_t n)
{
	return (n + 127) / 128 * 128;
}

// takes a MacBinary file apart; returns 0 if it isn't one
static int unpack_binary(const uint8_t* in, size_t len, struct transfer* t)
{
	struct telex_header* h = &t->header;

	if (len < BINARY_HEADER || in[0] != 0 || in[74] != 0 || in[82] != 0) return 0;
	size_t name = in[1];
	if (name == 0 || name > TELEX_NAME_MAX) return 0;

	// version I has no checksum, only zeroes
	int checked = crc16(in, 124) == get(in + 124, 2);
	for (int i = 99; i < BINARY_HEADER && !checked; i++)
		if (in[i] != 0) return 0;

	size_t data = get(in + 83, 4), resource = get(in + 87, 4);
	if (data > FILE_BIGGEST || resource > FILE_BIGGEST) return 0;
	size_t start = BINARY_HEADER + (checked ? padded(get(in + 120, 2)) : 0);
	size_t second = start + padded(data);
	if (start + data > len || (resource > 0 && second + resource > len)) return 0;

	memset(h, 0, sizeof(*h));
	memcpy(h->name, in + 2, name);
	h->type = get(in + 65, 4);
	h->creator = get(in + 69, 4);
	h->flags = (uint16_t)(in[73] << 8 | (checked ? in[101] : 0));
	h->created = get(in + 91, 4);
	h->modified = get(in + 95, 4);
	h->data = (uint32_t)data;
	h->resource = (uint32_t)resource;

	t->bytes = malloc(data + resource + 1);
	if (t->bytes == NULL) return 0;
	memcpy(t->bytes, in + start, data);
	if (resource > 0) memcpy(t->bytes + data, in + second, resource);
	return 1;
}

// LF (or CR LF) to CR, and UTF-8 to Mac Roman if that is what it is
static size_t mac_text(uint8_t* to, const uint8_t* from, size_t len, int* lost)
{
	size_t i = 0;
	while (i < len)
	{
		size_t n = utf8_length(from + i, len - i);
		if (n == 0) break;
		i += n;
	}
	int utf8 = i == len;

	uint8_t* lines = malloc(len + 1);
	if (lines == NULL) return 0;
	size_t n = 0;
	for (i = 0; i < len; i++)
	{
		if (from[i] == '\r' && i + 1 < len && from[i + 1] == '\n') continue;
		lines[n++] = from[i] == '\n' ? '\r' : from[i];
	}
	// a byte order mark means nothing on a Mac
	size_t skip = utf8 && n >= 3 && memcmp(lines, "\xef\xbb\xbf", 3) == 0 ? 3 : 0;

	if (utf8) n = to_mac((char*)to, (const char*)lines + skip, n - skip, lost);
	else memcpy(to, lines, n);
	free(lines);
	return n;
}

// a Mac name from a Linux one: short enough, ending kept, nothing it can't have
static void mac_name(char to[TELEX_NAME_MAX + 1], const char* name)
{
	char whole[1024];
	int lost = 0;
	size_t len = strlen(name);

	if (len > sizeof(whole) - 1) len = sizeof(whole) - 1;
	len = to_mac(whole, name, len, &lost);
	whole[len] = '\0';
	for (size_t i = 0; i < len; i++)
		if (whole[i] == ':') whole[i] = '/';
	if (whole[0] == '.') whole[0] = '_';

	const char* dot = strrchr(whole, '.');
	size_t tail = dot != NULL && strlen(dot) < 8 ? strlen(dot) : 0;
	if (len <= TELEX_NAME_MAX) memcpy(to, whole, len + 1);
	else
	{
		memcpy(to, whole, TELEX_NAME_MAX - tail);
		memcpy(to + TELEX_NAME_MAX - tail, whole + len - tail, tail);
		to[TELEX_NAME_MAX] = '\0';
	}
}

const char* file_load(const char* path, struct transfer* t, int* lost)
{
	struct stat info;
	const char* slash = strrchr(path, '/');
	const char* name = slash == NULL ? path : slash + 1;

	memset(t, 0, sizeof(*t));
	*lost = 0;
	if (stat(path, &info) != 0) return strerror(errno);
	if (!S_ISREG(info.st_mode)) return "only a file can be sent, not a folder";
	if ((uint64_t)info.st_size > FILE_BIGGEST) return "it is too big";

	size_t len = (size_t)info.st_size;
	uint8_t* in = malloc(len + 1);
	if (in == NULL) return "not enough memory";
	FILE* f = fopen(path, "rb");
	if (f == NULL || fread(in, 1, len, f) != len)
	{
		if (f != NULL) fclose(f);
		free(in);
		return "it could not be read";
	}
	fclose(f);

	if (strcasecmp(ending_of(name), "bin") == 0 && unpack_binary(in, len, t))
	{
		free(in);
		return NULL;
	}

	struct telex_header* h = &t->header;
	mac_name(h->name, name);
	h->type = h->creator = get((const uint8_t*)"????", 4);
	for (size_t i = 0; i < sizeof(blessings) / sizeof(blessings[0]); i++)
		if (listed(blessings[i].endings, ending_of(name)))
		{
			h->type = get((const uint8_t*)blessings[i].codes, 4);
			h->creator = get((const uint8_t*)blessings[i].codes + 4, 4);
		}

	struct tm local;
	localtime_r(&info.st_mtime, &local);
	h->created = h->modified = (uint32_t)(info.st_mtime + local.tm_gmtoff + MAC_EPOCH);

	if (is_text(name))
	{
		t->bytes = malloc(len + 1);
		if (t->bytes != NULL) h->data = (uint32_t)mac_text(t->bytes, in, len, lost);
		free(in);
		if (t->bytes == NULL) return "not enough memory";
	}
	else
	{
		t->bytes = in;
		h->data = (uint32_t)len;
	}
	return NULL;
}

void file_drop(struct transfer* t)
{
	free(t->bytes);
	t->bytes = NULL;
}

// the Mac name as a Linux one, which can't have a slash or control characters
static void linux_name(char* to, const char* name)
{
	for (; *name != '\0'; name++)
	{
		unsigned char c = (unsigned char)*name;
		if (c >= 128)
		{
			strcpy(to, table[c - 128]);
			to += strlen(to);
		}
		else *to++ = c == '/' ? ':' : c < ' ' || c == 127 ? '?' : (char)c;
	}
	*to = '\0';
}

// creates "name", or "name 2" and so on, the number going before any ending
static FILE* create_new(const char* wanted, char* name, size_t room)
{
	const char* dot = strrchr(wanted, '.');
	int stem = dot == NULL || dot == wanted ? (int)strlen(wanted) : (int)(dot - wanted);

	for (int copy = 1; copy < 1000; copy++)
	{
		if (copy == 1) snprintf(name, room, "%s", wanted);
		else snprintf(name, room, "%.*s %d%s", stem, wanted, copy, wanted + stem);

		int fd = open(name, O_WRONLY | O_CREAT | O_EXCL, 0666);
		if (fd >= 0) return fdopen(fd, "wb");
		if (errno != EEXIST) return NULL;
	}
	errno = EEXIST;
	return NULL;
}

static int write_padded(FILE* f, const uint8_t* data, size_t len)
{
	static const uint8_t zeroes[128];
	size_t rest = padded(len) - len;

	return fwrite(data, 1, len, f) == len && fwrite(zeroes, 1, rest, f) == rest;
}

static int write_binary(FILE* f, const struct transfer* t)
{
	const struct telex_header* h = &t->header;
	uint8_t out[BINARY_HEADER] = { 0 };

	out[1] = (uint8_t)strlen(h->name);
	memcpy(out + 2, h->name, out[1]);
	put(out + 65, h->type, 4);
	put(out + 69, h->creator, 4);
	out[73] = (uint8_t)(h->flags >> 8);
	put(out + 83, h->data, 4);
	put(out + 87, h->resource, 4);
	put(out + 91, h->created, 4);
	put(out + 95, h->modified, 4);
	out[101] = (uint8_t)h->flags;
	out[122] = out[123] = 129; // MacBinary II
	put(out + 124, crc16(out, 124), 2);

	return fwrite(out, 1, sizeof(out), f) == sizeof(out) && write_padded(f, t->bytes, h->data)
			&& write_padded(f, t->bytes + h->data, h->resource);
}

// CR to LF, and Mac Roman to UTF-8
static int write_text(FILE* f, const uint8_t* data, size_t len)
{
	for (size_t i = 0; i < len; i++)
	{
		int ok = data[i] >= 128 ? fputs(table[data[i] - 128], f) >= 0
				: fputc(data[i] == '\r' ? '\n' : data[i], f) != EOF;
		if (!ok) return 0;
	}
	return 1;
}

// is it a text document, which arrives as its words alone?
static int is_document(const struct transfer* t)
{
	const char* name = t->header.name;

	if (t->header.data == 0 || memchr(t->bytes, '\0', t->header.data) != NULL) return 0;
	if (is_text(name)) return 1;
	if (t->header.type != get((const uint8_t*)"TEXT", 4)) return 0;
	for (size_t i = 0; i < sizeof(blessings) / sizeof(blessings[0]); i++)
		if (listed(blessings[i].endings, ending_of(name))) return 0;
	return 1;
}

const char* file_save(const struct transfer* t, char* name, size_t room)
{
	const struct telex_header* h = &t->header;
	char wanted[TELEX_NAME_MAX * 4 + 8];

	linux_name(wanted, h->name);
	int text = is_document(t);
	int binary = !text && h->resource > 0;
	// the ending is what gets it converted back, and blessed, on the way home
	if (text && !is_text(h->name)) strcat(wanted, ".txt");
	if (binary) strcat(wanted, ".bin");

	FILE* f = create_new(wanted, name, room);
	if (f == NULL) return strerror(errno);

	int ok = binary ? write_binary(f, t)
			: text ? write_text(f, t->bytes, h->data)
			: fwrite(t->bytes, 1, h->data, f) == h->data;
	int err = errno;
	if (fclose(f) != 0 && ok)
	{
		ok = 0;
		err = errno;
	}
	if (ok) return NULL;
	unlink(name);
	return strerror(err);
}
