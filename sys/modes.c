#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "dat.h"
#include "fns.h"

/*
 * The number key in name, a digit from 0 to max: dflt where the key is
 * missing or empty, and dflt with a line saying so for any other value.
 */
static int32_t
digit(char *name, char *key, int32_t dflt, int32_t max)
{
	char *s;

	s = (char*)Def_ReadString((unsigned char*)name, (unsigned char*)key);
	if (s == NULL || *s == '\0')
		return dflt;
	if (s[0] >= '0' && s[0] <= '0' + max && s[1] == '\0')
		return s[0] - '0';
	fprintf(stderr, "lba: %s: %s %s: not from 0 to %d, %d taken\n", name, key, s, (int)max, (int)dflt);
	return dflt;
}

typedef struct Gamekey Gamekey;

/* a key of lba.cfg the game's own code reads, its default, and its greatest number */
struct Gamekey
{
	char	*key;
	int32_t	dflt;
	int32_t	max;
};

/*
 * gamekeys: the keys of lba.cfg the game's own code reads
 * (sources/perso.c), each with its default, the value sys/lba.cfg holds
 * (cfgtest holds the two to each other)
 */
static Gamekey	gamekeys[] = {
	{"CombatAuto", 1, 1},
	{"Shadow", 2, 2},
	{"SceZoom", 1, 1},
	{"FillDetails", 2, 2},
};

/* gamekey: the key of gamekeys in the configuration file name, read as digit reads it, with its default */
int32_t
gamekey(char *name, char *key)
{
	Gamekey *k;

	for (k = gamekeys; k < gamekeys + nelem(gamekeys); k++)
		if (strcmp(k->key, key) == 0)
			return digit(name, key, k->dflt, k->max);
	fatal("no game's key %s", key);
	return 0;
}

/* gamekeyname: the key of gamekeys n, NULL past the last */
char*
gamekeyname(int n)
{
	if (n < 0 || n >= (int)nelem(gamekeys))
		return NULL;
	return gamekeys[n].key;
}

/*
 * readplatform: the port's keys of the configuration file name, read
 * once its places are set, each the value sys/lba.cfg holds where the
 * file leaves it out (cfgtest holds the two to each other).
 */
void
readplatform(char *name)
{
	/*
	 * FEATURE: LbaWin's settings, Hit walls among them, read once the
	 * configuration file's places are set, as the Classic 3.2.3 reads
	 * them after its InitConfigFile.
	 */
	ReadLbaWinSettings();
	/*
	 * FEATURE: the screen on the whole display or in a window, as
	 * LbaWinFullScreen last left it, the default kept when the key is
	 * missing, read after LbaWin's settings as the Classic 3.2.3's
	 * InitWindows (TLBA1C.exe 0x427a90) reads it.
	 */
	Def_ReadValue2((unsigned char*)name, (unsigned char*)"LbaWinFullScreen", &FlagFullScreen);
}
