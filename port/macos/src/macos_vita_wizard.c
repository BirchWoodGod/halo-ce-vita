/*
MACOS_VITA_WIZARD.C

Setup's Vita page (port/linux/src/vita_wizard.h): macOS's removable drives
and Steam folders. Written against the macOS SDK's headers and not yet run
on a Mac.

A drive is offered when it is a volume in /Volumes that Disk Arbitration
calls removable or ejectable, or not internal (card readers, USB sticks, a
Vita in USB mode), by the name Finder shows. The startup disk never is.

Steam on a Mac has no Master Chief Collection, so a Mac's players mostly
have their Xbox files or an MCC folder copied from a PC: the page offers
those first (vw_os_own_files_first). MCC installed through CrossOver or
Whisky is in a bottle's own Steam folder, which is looked in as well.
*/

#include <CoreFoundation/CoreFoundation.h>
#include <DiskArbitration/DiskArbitration.h>

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../linux/src/vita_wizard.h"

/* (built whatever the game's modes: the Mac's own units are compiled without the modes' switch, and the page's units,
which are, ask for these) */

int vw_os_own_files_first(void)
{
	return 1;
}

/* each bottle's Steam folder in a folder of bottles */
static int bottles(const char *home, const char *folder, char (*roots)[VW_PATH], int count, int maximum)
{
	char path[VW_PATH];
	struct dirent *entry;
	DIR *directory;

	if (snprintf(path, sizeof(path), "%s/%s", home, folder) >= (int)sizeof(path) || !(directory = opendir(path)))
		return count;
	while (count < maximum && (entry = readdir(directory)) != NULL)
	{
		if (entry->d_name[0] == '.')
			continue;
		if (snprintf(roots[count], VW_PATH, "%s/%s/drive_c/Program Files (x86)/Steam", path, entry->d_name) < VW_PATH)
			count++;
	}
	closedir(directory);
	return count;
}

int vw_os_steam_roots(char (*roots)[VW_PATH], int maximum)
{
	const char *home = getenv("HOME");
	int count = 0;

	if (!home || home[0] != '/')
		return 0;
	if (count < maximum && snprintf(roots[count], VW_PATH, "%s/Library/Application Support/Steam", home) < VW_PATH)
		count++;
	count = bottles(home, "Library/Application Support/CrossOver/Bottles", roots, count, maximum);
	count = bottles(home, "Library/Containers/com.isaacmarovitz.Whisky/Bottles", roots, count, maximum);
	count = bottles(home, "Library/Application Support/com.isaacmarovitz.Whisky/Bottles", roots, count, maximum);
	return count;
}

static int flag(CFDictionaryRef description, CFStringRef key, int fallback)
{
	CFTypeRef value = CFDictionaryGetValue(description, key);

	return value && CFGetTypeID(value) == CFBooleanGetTypeID() ? CFBooleanGetValue((CFBooleanRef)value) : fallback;
}

int vw_os_drives(char (*roots)[VW_PATH], char (*labels)[VW_NAME], int maximum)
{
	DASessionRef session = DASessionCreate(kCFAllocatorDefault);
	DIR *volumes = opendir("/Volumes");
	struct dirent *entry;
	int count = 0;

	while (session && volumes && count < maximum && (entry = readdir(volumes)) != NULL)
	{
		char path[VW_PATH];
		CFURLRef url;
		DADiskRef disk;
		CFDictionaryRef description;

		if (entry->d_name[0] == '.' || snprintf(path, sizeof(path), "/Volumes/%s", entry->d_name) >= (int)sizeof(path))
			continue;
		url = CFURLCreateFromFileSystemRepresentation(kCFAllocatorDefault, (const UInt8 *)path, (CFIndex)strlen(path), true);
		disk = url ? DADiskCreateFromVolumePath(kCFAllocatorDefault, session, url) : NULL;
		description = disk ? DADiskCopyDescription(disk) : NULL;
		if (description)
		{
			int removable = flag(description, kDADiskDescriptionMediaRemovableKey, 0) ||
				flag(description, kDADiskDescriptionMediaEjectableKey, 0) ||
				!flag(description, kDADiskDescriptionDeviceInternalKey, 1);
			int network = flag(description, kDADiskDescriptionVolumeNetworkKey, 0);

			if (removable && !network)
			{
				snprintf(roots[count], VW_PATH, "%s", path);
				snprintf(labels[count], VW_NAME, "%s", entry->d_name);
				count++;
			}
			CFRelease(description);
		}
		if (disk)
			CFRelease(disk);
		if (url)
			CFRelease(url);
	}
	if (volumes)
		closedir(volumes);
	if (session)
		CFRelease(session);
	return count;
}
