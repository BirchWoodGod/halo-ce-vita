/*
WIN32_VITA_WIZARD.C

Setup's Vita page (port/linux/src/vita_wizard.h): Windows' removable drives
and Steam folders.

A drive is offered when Windows calls it removable (GetDriveType: card
readers, USB sticks, a Vita in USB mode), by its letter and the name
Explorer shows. Steam's folder is the registry's (steam_workshop.h's
reader, the one the app's own finder uses) and the usual Program Files
places.
*/

#include <windows.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../linux/src/vita_wizard.h"
#include "../../linux/src/steam_workshop.h"

#ifdef HALO_HALO2

int vw_os_own_files_first(void)
{
	return 0;
}

int vw_os_steam_roots(char (*roots)[VW_PATH], int maximum)
{
	char (*found)[STEAM_WORKSHOP_PATH_SIZE] = malloc(sizeof(*found) * 8);
	const char *program_files[2];
	int count = 0, index, registry;

	program_files[0] = getenv("ProgramFiles(x86)");
	program_files[1] = getenv("ProgramFiles");
	registry = found ? steam_workshop_windows_roots(found, 8) : 0;
	for (index = 0; index < registry && count < maximum; index++)
		snprintf(roots[count++], VW_PATH, "%s", found[index]);
	free(found);
	for (index = 0; index < 2 && count < maximum; index++)
	{
		if (program_files[index] && program_files[index][0])
			snprintf(roots[count++], VW_PATH, "%s/Steam", program_files[index]);
	}
	return count;
}

int vw_os_drives(char (*roots)[VW_PATH], char (*labels)[VW_NAME], int maximum)
{
	DWORD drives = GetLogicalDrives();
	int count = 0, letter;

	/* (A: and B: are floppy drives: asking them spins them up) */
	for (letter = 2; letter < 26 && count < maximum; letter++)
	{
		char root[8], name[MAX_PATH + 1] = "";
		UINT old_mode;

		if (!(drives & (1u << letter)))
			continue;
		snprintf(root, sizeof(root), "%c:\\", 'A' + letter);
		if (GetDriveTypeA(root) != DRIVE_REMOVABLE)
			continue;
		/* (a reader with no card in it: no "insert a disk" box) */
		old_mode = SetErrorMode(SEM_FAILCRITICALERRORS);
		if (GetVolumeInformationA(root, name, sizeof(name), NULL, NULL, NULL, NULL, 0))
		{
			snprintf(roots[count], VW_PATH, "%c:/", 'A' + letter);
			if (name[0])
				snprintf(labels[count], VW_NAME, "%.40s (%c:)", name, 'A' + letter);
			else
				snprintf(labels[count], VW_NAME, "Drive %c:", 'A' + letter);
			count++;
		}
		SetErrorMode(old_mode);
	}
	return count;
}

#endif
