#include "termy.h"
#include "console.h"
#include "info.h"

#include <CommResources.h>
#include <CRMSerialDevices.h>
#include <Devices.h>
#include <Files.h>
#include <Folders.h>
#include <Gestalt.h>
#include <LowMem.h>
#include <MacTCP.h>
#include <Script.h>
#include <TextUtils.h>

#include <stdio.h>

#define APPLETALK_DRIVER (-10) // .MPP

static void print(const char* s)
{
	terminal_write(s, strlen(s));
}

static void print_pascal(const unsigned char* s)
{
	terminal_write((const char*)&s[1], s[0]);
}

static void heading(const char* text)
{
	print(name_style(NAME_FOLDER));
	print(text);
	print("\033[0m\r\n");
}

// starts a line with its name, padded so the values line up
static void label(const char* name)
{
	char text[24];
	snprintf(text, sizeof(text), "%-14s", name);
	print(name_style(NAME_FOLDER));
	print(text);
	print("\033[0m");
}

static void line(const char* name, const char* value)
{
	label(name);
	print(value);
	print("\r\n");
}

static void size_text(char* text, size_t len, unsigned long k)
{
	if (k < 1024) snprintf(text, len, "%lu K", k);
	else
	{
		const char* unit = "MB";
		if (k >= 1024 * 1024)
		{
			k /= 1024;
			unit = "GB";
		}
		unsigned long tenths = (unsigned long)((k * 10ULL + 512) / 1024);
		if (tenths % 10 == 0) snprintf(text, len, "%lu %s", tenths / 10, unit);
		else snprintf(text, len, "%lu.%lu %s", tenths / 10, tenths % 10, unit);
	}
}

static long ask(OSType selector)
{
	long response = 0;
	return Gestalt(selector, &response) == noErr ? response : 0;
}

static int has_bit(OSType selector, int bit)
{
	return (ask(selector) >> bit) & 1;
}

// a version as kept in 'vers' resources: 0x02518000 is 2.5.1
static void version_text(char* text, size_t len, unsigned long version)
{
	unsigned long major = version >> 24, minor = (version >> 20) & 0xf, bug = (version >> 16) & 0xf;
	if (bug != 0) snprintf(text, len, "%lx.%lu.%lu", major, minor, bug);
	else snprintf(text, len, "%lx.%lu", major, minor);
}

// "free of total" for a volume, which may be more than 4 GB
static void space_text(char* text, size_t len, const HParamBlockRec* volume)
{
	unsigned long long sectors = (unsigned long)volume->volumeParam.ioVAlBlkSiz / 512;
	char free_space[16], total[16];

	size_text(free_space, sizeof(free_space),
			(unsigned long)((unsigned short)volume->volumeParam.ioVFrBlk * sectors / 2));
	size_text(total, sizeof(total),
			(unsigned long)((unsigned short)volume->volumeParam.ioVNmAlBlks * sectors / 2));
	snprintf(text, len, "%s free of %s", free_space, total);
}

static void screen_text(char* text, size_t len, GDHandle screen)
{
	Rect r = (**screen).gdRect;
	int bits = (**(**screen).gdPMap).pixelSize;
	const char* kind = TestDeviceAttribute(screen, gdDevType) ? "colors" : "grays";
	char colors[32];

	if (bits == 1) snprintf(colors, sizeof(colors), "black and white");
	else if (bits == 16) snprintf(colors, sizeof(colors), "thousands of %s", kind);
	else if (bits > 16) snprintf(colors, sizeof(colors), "millions of %s", kind);
	else snprintf(colors, sizeof(colors), "%d %s", 1 << bits, kind);

	snprintf(text, len, "%d x %d, %s", r.right - r.left, r.bottom - r.top, colors);
}

// System 7.6's own list of names says only "Macintosh", so here are the 68030
// and 68040 models by the ID Gestalt gives them
static const struct
{
	short id;
	const char* name;
} models[] = {
	{ 7, "IIx" }, { 8, "IIcx" }, { 9, "SE/30" }, { 11, "IIci" },
	{ 13, "IIfx" }, { 18, "IIsi" }, { 20, "Quadra 900" }, { 21, "PowerBook 170" },
	{ 22, "Quadra 700" }, { 23, "Classic II" }, { 25, "PowerBook 140" },
	{ 26, "Quadra 950" }, { 27, "LC III" }, { 29, "PowerBook Duo 210" }, { 30, "Centris 650" },
	{ 32, "PowerBook Duo 230" }, { 33, "PowerBook 180" }, { 34, "PowerBook 160" },
	{ 35, "Quadra 800" }, { 36, "Quadra 650" }, { 37, "LC II" }, { 38, "PowerBook Duo 250" },
	{ 44, "IIvi" }, { 45, "Performa 600" }, { 48, "IIvx" }, { 49, "Color Classic" },
	{ 50, "PowerBook 165c" }, { 52, "Centris 610" }, { 53, "Quadra 610" }, { 54, "PowerBook 145" },
	{ 56, "LC 520" }, { 60, "Quadra 660AV" }, { 62, "Performa 460" }, { 71, "PowerBook 180c" },
	{ 72, "PowerBook 500 series" }, { 77, "PowerBook Duo 270c" }, { 78, "Quadra 840AV" },
	{ 80, "LC 550" }, { 84, "PowerBook 165" }, { 85, "PowerBook 190" }, { 88, "TV" },
	{ 89, "LC 475" }, { 92, "LC 575" }, { 94, "Quadra 605" }, { 98, "Quadra 630" },
	{ 99, "LC 580" }, { 102, "PowerBook Duo 280" }, { 103, "PowerBook Duo 280c" },
	{ 115, "PowerBook 150" },
};

static void computer(void)
{
	long machine = ask(gestaltMachineType);
	label("Computer");

	for (size_t i = 0; i < sizeof(models) / sizeof(models[0]); i++)
	{
		if (models[i].id != machine) continue;
		print("Macintosh ");
		print(models[i].name);
		print("\r\n");
		return;
	}

	Str255 name;
	GetIndString(name, kMachineNameStrID, (short)machine);

	// the System's names can start with spaces, some of them non-breaking
	int start = 1;
	while (start <= name[0] && (name[start] <= ' ' || name[start] == 0xCA)) start++;
	if (start <= name[0]) terminal_write((const char*)&name[start], (size_t)(name[0] - start + 1));
	else print("unknown Macintosh");
	print("\r\n");
}

static void short_report(void)
{
	char text[96];

	computer();

	long system = ask(gestaltSystemVersion);
	version_text(text, sizeof(text), (unsigned long)system << 16);
	line("System", text);

	// Gestalt counts processors from 1 for the 68000
	long cpu = ask(gestaltProcessorType);
	snprintf(text, sizeof(text), "680%ld0%s", cpu - 1,
			ask(gestaltFPUType) != gestaltNoFPU ? ", with FPU" : "");
	line("Processor", text);

	char ram[16], unused[16];
	size_text(ram, sizeof(ram), (unsigned long)ask(gestaltPhysicalRAMSize) / 1024);
	size_text(unused, sizeof(unused), (unsigned long)TempFreeMem() / 1024);
	snprintf(text, sizeof(text), "%s, %s free", ram, unused);
	line("Memory", text);

	// the startup disk is the one with the System Folder
	short vref = 0;
	long dir = 0;
	HParamBlockRec volume;
	memset(&volume, 0, sizeof(volume));
	if (FindFolder(kOnSystemDisk, kSystemFolderType, kDontCreateFolder, &vref, &dir) == noErr)
	{
		volume.volumeParam.ioVRefNum = vref;
		if (PBHGetVInfoSync(&volume) == noErr)
		{
			space_text(text, sizeof(text), &volume);
			line("Disk", text);
		}
	}

	screen_text(text, sizeof(text), GetMainDevice());
	line("Screen", text);
}

static void disks(void)
{
	heading("Disks");
	for (short i = 1; ; i++)
	{
		HParamBlockRec volume;
		Str255 name;
		memset(&volume, 0, sizeof(volume));
		volume.volumeParam.ioNamePtr = name;
		volume.volumeParam.ioVolIndex = i;
		if (PBHGetVInfoSync(&volume) != noErr) break;

		// shared and foreign disks are handled by a file system of their own
		const char* format = volume.volumeParam.ioVFSID != 0 ? "shared or foreign"
				: (unsigned short)volume.volumeParam.ioVSigWord == 0xD2D7 ? "MFS" : "HFS";
		char space[64];
		space_text(space, sizeof(space), &volume);

		print("  ");
		print(name_style(NAME_FOLDER));
		print_pascal(name);
		print("\033[0m: ");
		print(space);
		print(", ");
		print(format);
		print("\r\n");
	}
}

static void screens(void)
{
	heading("Screens");
	for (GDHandle screen = GetDeviceList(); screen != NULL; screen = GetNextDevice(screen))
	{
		if (!TestDeviceAttribute(screen, screenDevice) || !TestDeviceAttribute(screen, screenActive)) continue;

		char text[96];
		screen_text(text, sizeof(text), screen);
		print("  ");
		print(text);
		print(TestDeviceAttribute(screen, mainScreen) ? ", main\r\n" : "\r\n");
	}
}

static void memory(void)
{
	heading("Memory");
	line("  Virtual", has_bit(gestaltVMAttr, gestaltVMPresent) ? "on" : "off");
	line("  32-bit", has_bit(gestaltAddressingModeAttr, gestalt32BitAddressing) ? "on" : "off");
}

static void software(void)
{
	char text[32];
	heading("Software");

	long quickdraw = ask(gestaltQuickdrawVersion);
	if (quickdraw == 0) snprintf(text, sizeof(text), "original");
	else snprintf(text, sizeof(text), "%lx.%lx", (quickdraw >> 8) & 0xff, (quickdraw >> 4) & 0xf);
	line("  QuickDraw", text);

	unsigned long quicktime = (unsigned long)ask(gestaltQuickTimeVersion);
	if (quicktime == 0) snprintf(text, sizeof(text), "none");
	else version_text(text, sizeof(text), quicktime);
	line("  QuickTime", text);

	// some versions answer with only the top half of a 'vers' number
	unsigned long script = (unsigned long)ask(gestaltAppleScriptVersion);
	if (script == 0) snprintf(text, sizeof(text), "none");
	else version_text(text, sizeof(text), script > 0xffff ? script : script << 16);
	line("  AppleScript", text);
}

// is the MacTCP control panel installed?
static int has_mactcp(void)
{
	short vref = 0;
	long dir = 0;
	if (FindFolder(kOnSystemDisk, kControlPanelFolderType, kDontCreateFolder, &vref, &dir) != noErr) return 0;

	for (short i = 1; ; i++)
	{
		CInfoPBRec info;
		Str255 name;
		memset(&info, 0, sizeof(info));
		info.hFileInfo.ioNamePtr = name;
		info.hFileInfo.ioVRefNum = vref;
		info.hFileInfo.ioDirID = dir;
		info.hFileInfo.ioFDirIndex = i;
		if (PBGetCatInfoSync(&info) != noErr) return 0;
		if (!(info.hFileInfo.ioFlAttrib & ioDirMask) && info.hFileInfo.ioFlFndrInfo.fdCreator == 'mtcp') return 1;
	}
}

// the MacTCP driver's refnum, if something has it open already, else 0
static short open_mactcp(void)
{
	for (short unit = 0; unit < LMGetUnitTableEntryCount(); unit++)
	{
		short ref = (short)~unit;
		DCtlHandle driver = GetDCtlEntry(ref);
		if (driver == NULL || *driver == NULL || (**driver).dCtlDriver == NULL) continue;
		if (!((**driver).dCtlFlags & dOpenedMask)) continue;

		// a driver in memory is held by a handle, one in ROM by a pointer
		DRVRHeaderPtr header = (**driver).dCtlFlags & dRAMBasedMask
				? *(DRVRHeader**)(**driver).dCtlDriver : (DRVRHeaderPtr)(**driver).dCtlDriver;
		if (header != NULL && EqualString(header->drvrName, (ConstStr255Param)"\p.IPP", false, true))
			return ref;
	}
	return 0;
}

// Asking could start up an idle connection, so only when networking is running
static void address(void)
{
	short ref = open_mactcp();
	int running = ref != 0 || (ask(gestaltOpenTpt) & gestaltOpenTptLoadedMask);
	struct GetAddrParamBlock block;
	memset(&block, 0, sizeof(block));

	if (running && ref == 0 && OpenDriver((ConstStr255Param)"\p.IPP", &ref) != noErr) running = 0;
	if (running)
	{
		block.ioCRefNum = ref;
		block.csCode = ipctlGetAddr;
		if (PBControlSync((ParmBlkPtr)&block) != noErr) running = 0;
	}

	unsigned long ip = running ? block.ourAddress : 0;
	char text[20];
	snprintf(text, sizeof(text), "%lu.%lu.%lu.%lu",
			ip >> 24, (ip >> 16) & 0xff, (ip >> 8) & 0xff, ip & 0xff);
	line("  Address", ip != 0 ? text : "not connected");
}

static void network(void)
{
	char text[48];
	heading("Network");

	if (ask(gestaltOpenTpt) & gestaltOpenTptPresentMask)
	{
		unsigned long version = (unsigned long)ask(gestaltOpenTptVersions);
		char number[24] = "";
		if (version != 0) version_text(number, sizeof(number), version);
		snprintf(text, sizeof(text), "Open Transport %s", number);
	}
	else snprintf(text, sizeof(text), "%s", has_mactcp() ? "MacTCP" : "none");
	line("  TCP/IP", text);
	address();

	// AppleTalk is on while its driver is open
	DCtlHandle driver = GetDCtlEntry(APPLETALK_DRIVER);
	line("  AppleTalk", driver != NULL && ((**driver).dCtlFlags & dOpenedMask) ? "on" : "off");
}

static void serial_ports(void)
{
	int count = 0;
	label("  Serial");

	if (ask(gestaltCRMAttr) != 0 && InitCRM() == noErr)
	{
		long last = 0;
		for (;;)
		{
			CRMRec wanted;
			memset(&wanted, 0, sizeof(wanted));
			wanted.qType = crmType;
			wanted.crmVersion = curCRMVersion;
			wanted.crmDeviceType = crmSerialDevice;
			wanted.crmDeviceID = last;

			CRMRecPtr found = CRMSearch(&wanted);
			if (found == NULL) break;
			last = found->crmDeviceID;

			CRMSerialPtr port = (CRMSerialPtr)found->crmAttributes;
			if (port == NULL || port->name == NULL) continue;
			if (count++ > 0) print(", ");
			print_pascal(*port->name);
		}
	}
	print(count == 0 ? "none\r\n" : "\r\n");
}

static void hardware(void)
{
	heading("Hardware");
	label("  Sound");
	print(has_bit(gestaltSoundAttr, gestaltStereoCapability) ? "stereo" : "mono");
	print(has_bit(gestaltSoundAttr, gestalt16BitSoundIO) ? ", 16-bit\r\n" : ", 8-bit\r\n");
	serial_ports();
}

static void footer(const char* keys)
{
	print("\r\n");
	print(keys);
}

static void extended_report(void)
{
	disks();
	screens();
	memory();
	software();
	network();
	hardware();
}

void info_start(void)
{
	// another program gets all of it at once, with no keys to press
	if (con.by_program)
	{
		short_report();
		extended_report();
		return;
	}

	con.info = 1;
	print("\033[?25l");
	short_report();
	footer("e  extended    q  leave");
}

int info_key(unsigned char c)
{
	if (c == 'q' || c == 'Q' || c == 0x03)
	{
		// the report stays; only the line about keys goes
		print("\r\033[K\033[?25h");
		con.info = 0;
		return 0;
	}

	if ((c == 'e' || c == 'E') && con.info == 1)
	{
		con.info = 2;
		print("\r\033[K");
		extended_report();
		footer("q  leave");
	}
	return 1;
}
