#include <dirent.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif
#include "dat.h"
#include "fns.h"

/*
 * The install the port starts in, as a player starts it from the
 * install's folder: the current directory, else the program's. An
 * install is known by files the port reads from it which the other
 * game's lacks, and gives the game's directories and its CD as binds
 * (files.c).
 *
 * The CD itself, a directory or an image of it, is played whole: the
 * game's directory on it is bound as the game's, and the CD as the CD.
 * It is sought in the folder, then among -c's CDs, which stand in any
 * install's CD's place, and without -c in the CD-ROM drives.
 *
 * The others are the Classic's folder, DotEmu's Enhanced Edition, its
 * files at the paths it reads them from, the floppy release, its CD -c's
 * alone, or a DOS install, LbaWin's and DotEmu's DOS copy among them. A
 * DOS install's CD is its parent, as the CD's LBA directory has it, else
 * a cue sheet or an ISO beside it, as the DOS copy has LBA.DAT, else a
 * CD-ROM drive's, as LBA.EXE's InitCDR asked MSCDEX for the drive
 * holding CD_LBA.
 *
 * An install's own saves are bound at the root after its files: LbaWin's
 * Save, the Classic's Save and its folder in the user's Saved Games
 * after it, DotEmu's saves. The game lists and loads them, and writes
 * every save into the preferences.
 *
 * A record and its replay leave the drives (setdrives) and the user's
 * folders out, so that a record plays to its input alone on every
 * system.
 */

enum
{
	Npath = 1024,
	Nline = 1024,
	Nmark = 2,
};

/* How an install's CD is found */
enum
{
	Cdrows,		/* its rows' */
	Cdsearch,	/* its parent's, an image beside it, a drive's */
};

typedef struct Disc Disc;
typedef struct Row Row;
typedef struct Install Install;

/* A CD the game came on. */
struct Disc
{
	char	*dir;	/* the game's directory on it */
	char	*mark;	/* the file it is known by */
	char	*cfg;	/* the settings its installer wrote for the game, or NULL for the CD's */
};

/* A bind an install makes: a directory or a file of its own bound at the game path path, on the CD's drive with cd set. */
struct Row
{
	int	cd;
	char	*path;
	char	*name;	/* under the install's root, "." for the root */
};

/* An install the port knows by the files marker names under its root. */
struct Install
{
	char	*name;
	char	*marker[Nmark];
	Row	row[Nrow];
	int	cdfrom;
	char	*saved;	/* its saves' folder under the user's Saved Games, or NULL */
};

static Disc discs[] = {
	{"LBA", "CD_LBA", NULL},
};

static Install installs[] = {
	{"the Classic", {"Common/RESS.HQR", "CommonClassic/TEXT.HQR"},
		{{0, "", "Common"}, {0, "", "CommonClassic"}, {0, "", "Save"}, {1, "", "."}}, Cdrows,
		"2point21/tlba-classic/Save"},
	{"the Enhanced Edition", {"resources/LBA_FILES/HQR/RESS.HQR"},
		{{0, "", "resources/LBA_FILES/HQR"},
		{0, "FLA", "resources/LBA_FILES/FLA"},
		{0, "FLA", "resources/LBA_FILES/HQR"},
		{0, "VOX", "resources/LBA_FILES/VOX/EN_VOICE"},
		{0, "VOX", "resources/LBA_FILES/VOX/FR_VOICE"},
		{0, "VOX", "resources/LBA_FILES/VOX/DE_VOICE"},
		{1, "Common/Midi", "resources/LBA_FILES/MIDI_MP3"},
		{1, "Common/Music", "resources/LBA_FILES/MUSIC"},
		{0, "", "saves"}}, Cdrows, NULL},
	{"the floppy release", {"RESS.HQR", "FLA_GIF.HQR"},
		{{0, "", "."}, {0, "", "Save"}}, Cdrows, NULL},
	{"a DOS install", {"TEXT.HQR", "LBA_GRI.HQR"},
		{{0, "", "."}, {0, "", "Save"}}, Cdsearch, NULL},
};

static char cfgname[] = "LBA.CFG";	/* the game's settings */
static char savedir[] = "";	/* the saves' directory in the game's */
static int drives = 1;	/* the CD-ROM drives sought, 0 for the tests */

/* Whether root holds each of i's markers. */
static int
holds(char *root, Install *i)
{
	char path[Npath];
	int k;

	for (k = 0; k < Nmark && i->marker[k] != NULL; k++)
		if (findhost(root, i->marker[k], path, sizeof path) < 0)
			return 0;
	return 1;
}

/* Whether a file's name ends in ext, whatever its case. */
static int
endsin(char *name, char *ext)
{
	size_t n, e;

	n = strlen(name);
	e = strlen(ext);
	return n > e && watcomstricmp(name+n-e, ext) == 0;
}

/* Which of the game's CDs path is, a directory or an image, by its mark or, with whole set, by the game it holds, or NULL. */
static Disc*
disc(char *path, int whole)
{
	char file[Npath], at[Npath], err[256];
	uint32_t s, size;
	Image *m;
	Disc *d;
	int found;

	found = 0;
	m = imageopen(path, err, sizeof err);
	for (d = discs; d < discs + nelem(discs); d++) {
		if (whole)
			snprintf(file, sizeof file, "%s/RESS.HQR", d->dir);
		else
			snprintf(file, sizeof file, "%s", d->mark);
		if (m != NULL)
			found = imagefile(m, file, &s, &size) == 0;
		else
			found = findhost(path, file, at, sizeof at) == 0;
		if (found)
			break;
	}
	if (m != NULL)
		imageclose(m);
	return found ? d : NULL;
}

/* The first by name of dir's cue sheets and ISOs that disc takes for the game's CD, into best: 0, or -1 for none. */
static int
findimage(char *dir, int whole, char *best, int n)
{
	char path[Npath];
	struct dirent *e;
	DIR *d;

	d = opendir(dir);
	if (d == NULL)
		return -1;
	best[0] = '\0';
	while ((e = readdir(d)) != NULL) {
		if (!endsin(e->d_name, ".cue") && !endsin(e->d_name, ".dat") && !endsin(e->d_name, ".iso"))
			continue;
		if (snprintf(path, sizeof path, "%s/%s", dir, e->d_name) >= (int)sizeof path)
			continue;
		if ((best[0] == '\0' || strcmp(path, best) < 0) && disc(path, whole) != NULL)
			snprintf(best, n, "%s", path);
	}
	closedir(d);
	return best[0] == '\0' ? -1 : 0;
}

#ifdef _WIN32
/* The root of the first CD-ROM drive holding the game's CD into out: 0, or -1. */
static int
cddrive(char *out, int n)
{
	char root[4];
	DWORD mask;
	UINT mode;
	int c, r;

	if (!drives)
		return -1;
	r = -1;
	mode = SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOOPENFILEERRORBOX);
	mask = GetLogicalDrives();
	for (c = 'C'; c <= 'Z' && r < 0; c++) {
		if ((mask & ((DWORD)1 << (c-'A'))) == 0)
			continue;
		snprintf(root, sizeof root, "%c:\\", c);
		if (GetDriveTypeA(root) == DRIVE_CDROM && disc(root, 0) != NULL) {
			snprintf(out, n, "%s", root);
			r = 0;
		}
	}
	SetErrorMode(mode);
	return r;
}
#else
/* s, a mount point as /proc/self/mounts writes it, its octal escapes (\040) undone. */
static void
unescape(char *s)
{
	char *d;

	for (d = s; *s != '\0'; d++) {
		if (s[0] == '\\' && s[1] >= '0' && s[1] <= '3' && s[2] >= '0' && s[2] <= '7' && s[3] >= '0' && s[3] <= '7') {
			*d = (char)((s[1]-'0')<<6 | (s[2]-'0')<<3 | (s[3]-'0'));
			s += 4;
		} else
			*d = *s++;
	}
	*d = '\0';
}

/* cdmount: the mount point of the first CD's file system (iso9660, udf) in mounts holding the game's CD into out: 0, or -1. */
int
cdmount(char *mounts, char *out, int n)
{
	char line[Nline], dev[Nline], mnt[Nline], type[64];
	FILE *f;
	int r;

	f = fopen(mounts, "r");
	if (f == NULL)
		return -1;
	r = -1;
	while (r < 0 && fgets(line, sizeof line, f) != NULL) {
		if (sscanf(line, "%1023s %1023s %63s", dev, mnt, type) != 3)
			continue;
		if (strcmp(type, "iso9660") != 0 && strcmp(type, "udf") != 0)
			continue;
		unescape(mnt);
		if (disc(mnt, 0) != NULL) {
			snprintf(out, n, "%s", mnt);
			r = 0;
		}
	}
	fclose(f);
	return r;
}

static int
cddrive(char *out, int n)
{
	if (!drives)
		return -1;
	return cdmount("/proc/self/mounts", out, n);
}
#endif

/* A bind's failure said, and the program ended. */
static void
cannot(char *what, char *err)
{
	fatal("%s: %s", what, err);
}

/* A DOS install's CD bound: its parent holding the game's CD, else an image beside it, else a CD-ROM drive's, else its parent, as -c's default. */
static void
searchcd(char *root)
{
	char cd[Npath], path[Npath], err[256];

	snprintf(cd, sizeof cd, "%s/..", root);
	if (disc(cd, 0) == NULL && (findimage(root, 0, path, sizeof path) == 0 || cddrive(path, sizeof path) == 0))
		snprintf(cd, sizeof cd, "%s", path);
	if (bindpath(1, "", cd, err, sizeof err) < 0)
		cannot(cd, err);
}

/* i's binds under root and saved, the user's Saved Games, the ncd CDs of cd in place of its CD's where given. */
static void
bindinstall(Install *i, char *root, char **cd, int ncd, const char *saved)
{
	char path[Npath], err[256];
	Row *r;
	int k;

	for (r = i->row; r < i->row + Nrow && r->path != NULL; r++) {
		if (r->cd && ncd > 0)
			continue;
		if (findhost(root, r->name, path, sizeof path) < 0)
			continue;
		if (isdir(path))
			k = bindpath(r->cd, r->path, path, err, sizeof err);
		else
			k = bindfile(r->cd, r->path, path, err, sizeof err);
		if (k < 0)
			cannot(path, err);
	}
	if (saved != NULL && i->saved != NULL && findhost(saved, i->saved, path, sizeof path) == 0
	&& bindpath(0, savedir, path, err, sizeof err) < 0)
		cannot(path, err);
	if (ncd > 0)
		bindcds(cd, ncd);
	else if (i->cdfrom == Cdsearch)
		searchcd(root);
}

/*
 * The CD at path, a directory or an image, played whole: the settings
 * its installer wrote and the game's directory on it bound as the
 * game's, and as the CD the ncd CDs of cd, or with none the CD itself.
 * 0, or -1 where it holds no game.
 */
static int
playwhole(char *path, char **cd, int ncd)
{
	char dir[Npath], err[256];
	Disc *d;
	int k;

	d = disc(path, 1);
	if (d == NULL)
		return -1;
	if (d->cfg != NULL && bindtext(0, cfgname, d->cfg, err, sizeof err) < 0)
		cannot(cfgname, err);
	if (findhost(path, d->dir, dir, sizeof dir) == 0)
		k = bindpath(0, "", dir, err, sizeof err);
	else
		k = bindimage(0, "", path, d->dir, err, sizeof err);
	if (k < 0 || (ncd == 0 && bindpath(1, "", path, err, sizeof err) < 0))
		cannot(path, err);
	bindcds(cd, ncd);
	return 0;
}

/* The install root holds, bound: its name, or NULL. */
static char*
recognize(char *root, char **cd, int ncd, const char *saved)
{
	char path[Npath];
	Install *i;

	if (disc(root, 0) != NULL && playwhole(root, cd, ncd) == 0)
		return "the CD";
	for (i = installs; i < installs + nelem(installs); i++)
		if (holds(root, i)) {
			bindinstall(i, root, cd, ncd, saved);
			return i->name;
		}
	if (findimage(root, 1, path, sizeof path) == 0 && playwhole(path, cd, ncd) == 0)
		return "the CD's image";
	return NULL;
}

/* setdrives: whether the CD-ROM drives are sought, as by default, or left out, as the tests and the records do. */
void
setdrives(int on)
{
	drives = on;
}

/*
 * startin: the binds of the install the port starts in, the current
 * directory's, else prog's, the program's directory (NULL for none), the
 * ncd CDs of cd in place of its CD where given, its saves in saved, the
 * user's Saved Games (NULL for none), among them, and the install's
 * name, said on standard error. With none found, the first of the ncd
 * CDs that holds the game plays whole, else with ncd 0 a CD-ROM drive's
 * CD, else the current directory is bound as -g . binds it, and as the
 * CD the ncd CDs, or with ncd 0 its parent as -c .. binds it, and the
 * name is NULL.
 */
char*
startin(char *pref, const char *prog, char **cd, int ncd, const char *saved)
{
	char root[Npath], err[256];
	char *name;
	int i;

	setpref(pref);
	snprintf(root, sizeof root, ".");
	name = recognize(root, cd, ncd, saved);
	if (name == NULL && prog != NULL) {
		snprintf(root, sizeof root, "%s", prog);
		name = recognize(root, cd, ncd, saved);
	}
	for (i = 0; name == NULL && i < ncd; i++) {
		snprintf(root, sizeof root, "%s", cd[i]);
		if (playwhole(root, cd, ncd) == 0)
			name = "the CD";
	}
	if (name == NULL && ncd == 0 && cddrive(root, sizeof root) == 0 && playwhole(root, cd, 0) == 0)
		name = "the CD";
	if (name != NULL) {
		fprintf(stderr, "lba: %s in %s\n", name, root);
		return name;
	}
	if (bindpath(0, "", ".", err, sizeof err) < 0 || (ncd == 0 && bindpath(1, "", "./..", err, sizeof err) < 0))
		cannot(".", err);
	bindcds(cd, ncd);
	return NULL;
}
