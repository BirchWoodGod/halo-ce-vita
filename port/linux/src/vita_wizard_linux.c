/*
VITA_WIZARD_LINUX.C

Setup's Vita page (vita_wizard.h): Linux's removable drives and Steam
folders. Windows' are port/windows/src/win32_vita_wizard.c, macOS's
port/macos/src/macos_vita_wizard.c; any other system has no drives to
offer (the player picks the card's folder) and the home folder's Steam.

A drive is offered when it is mounted from a device the kernel calls
removable (/sys/block/<device>/removable: card readers, USB sticks, a Vita
in USB mode), or mounted where the desktop mounts what is plugged in
(/run/media, /media). The system's own drives never are.
*/

#include "vita_wizard.h"

#if ((defined(HALO_HALO2) && !defined(HALO_ANDROID)) || defined(VITA_WIZARD_TEST)) && !defined(_WIN32) && !defined(__APPLE__)

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int vw_os_own_files_first(void)
{
	return 0;
}

int vw_os_steam_roots(char (*roots)[VW_PATH], int maximum)
{
	static const char *const places[] = { ".steam/steam", ".steam/root", ".local/share/Steam",
		".var/app/com.valvesoftware.Steam/.local/share/Steam", ".var/app/com.valvesoftware.Steam/data/Steam",
		"snap/steam/common/.local/share/Steam", ".steam/debian-installation" };
	const char *home = getenv("HOME");
	int count = 0;
	size_t index;

	if (!home || home[0] != '/')
		return 0;
	for (index = 0; index < sizeof(places) / sizeof(*places) && count < maximum; index++)
	{
		if (snprintf(roots[count], VW_PATH, "%s/%s", home, places[index]) < VW_PATH)
			count++;
	}
	return count;
}

#if defined(__linux__) && !defined(__ANDROID__)

/* a mount table's field, its \040 (and other octal) escapes undone */
static void unescape(const char *field, char *out, int size)
{
	int used = 0;

	while (*field && used + 1 < size)
	{
		if (field[0] == '\\' && field[1] >= '0' && field[1] <= '3' && field[2] >= '0' && field[2] <= '7' && field[3] >= '0' &&
			field[3] <= '7')
		{
			out[used++] = (char)((field[1] - '0') * 64 + (field[2] - '0') * 8 + (field[3] - '0'));
			field += 4;
		}
		else
			out[used++] = *field++;
	}
	out[used] = 0;
}

/* whether the kernel calls a partition's device removable (/dev/sdb1: sdb; /dev/mmcblk0p1: mmcblk0) */
static int device_removable(const char *device)
{
	char name[64], path[128], flag[8] = "";
	size_t length;
	FILE *file;

	if (strncmp(device, "/dev/", 5))
		return 0;
	snprintf(name, sizeof(name), "%s", device + 5);
	length = strlen(name);
	while (length && name[length - 1] >= '0' && name[length - 1] <= '9')
		name[--length] = 0;
	/* (mmcblk0p1, nvme0n1p1: the p before the partition's number goes too) */
	if (length > 1 && name[length - 1] == 'p' && name[length - 2] >= '0' && name[length - 2] <= '9')
		name[--length] = 0;
	if (!length || strchr(name, '/'))
		return 0;
	snprintf(path, sizeof(path), "/sys/block/%s/removable", name);
	if ((file = fopen(path, "r")) != NULL)
	{
		if (!fgets(flag, sizeof(flag), file))
			flag[0] = 0;
		fclose(file);
	}
	return flag[0] == '1';
}

int vw_os_drives(char (*roots)[VW_PATH], char (*labels)[VW_NAME], int maximum)
{
	static const char *const kinds[] = { "vfat", "exfat", "msdos", "fuseblk", "ntfs", "ntfs3", "ext2", "ext3", "ext4", "texfat" };
	FILE *mounts = fopen("/proc/mounts", "r");
	char line[VW_PATH * 2 + 256];
	int count = 0;

	while (mounts && count < maximum && fgets(line, sizeof(line), mounts))
	{
		char device[VW_PATH], where[VW_PATH], kind[64], mount[VW_PATH];
		const char *name;
		size_t index;
		int known = 0, other;

		if (sscanf(line, "%1023s %1023s %63s", device, where, kind) != 3)
			continue;
		for (index = 0; index < sizeof(kinds) / sizeof(*kinds); index++)
			known |= !strcmp(kind, kinds[index]);
		unescape(where, mount, sizeof(mount));
		if (!known || !strcmp(mount, "/") || !strncmp(mount, "/boot", 5) || !strncmp(mount, "/efi", 4))
			continue;
		if (!device_removable(device) && strncmp(mount, "/run/media/", 11) && strncmp(mount, "/media/", 7))
			continue;
		for (other = 0; other < count && strcmp(roots[other], mount); other++)
			;
		if (other < count)
			continue;
		snprintf(roots[count], VW_PATH, "%s", mount);
		name = strrchr(mount, '/');
		snprintf(labels[count], VW_NAME, "%s", name && name[1] ? name + 1 : mount);
		count++;
	}
	if (mounts)
		fclose(mounts);
	return count;
}

#else

int vw_os_drives(char (*roots)[VW_PATH], char (*labels)[VW_NAME], int maximum)
{
	(void)roots;
	(void)labels;
	(void)maximum;
	return 0;
}

#endif

#endif
