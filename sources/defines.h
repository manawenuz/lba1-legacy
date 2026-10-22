/*══════════════════════════════════════════════════════════════════════════*
		   █▀▀▀▄ █▀▀▀▀ █▀▀▀▀  █    ██▄ █ █▀▀▀▀ ██▀▀▀
		   ██  █ ██▀▀  ██▀▀   ██   ██▀██ ██▀▀  ▀▀▀▀█
		   ▀▀▀▀  ▀▀▀▀▀ ▀▀     ▀▀   ▀▀  ▀ ▀▀▀▀▀ ▀▀▀▀▀
 *══════════════════════════════════════════════════════════════════════════*/
/*──────────────────────────────────────────────────────────────────────────*/
// Cdrom Version si pas define version disk
//#define	CDROM	1

// mettre ce define pour une version travail seulement
// en cdrom pas d'importance ATTENTION à supprimer pour version disk
// #define MAGOUILLE_FLA_HD	1

/*----------------*/

// demo 3 cubes
// #define	DEMO	1

// sauvegarde ecran/acceleration/infos
//#define	DEBUG_TOOLS	1

/*----------------*/

// Brick, Gri et Bll dans .HQR
#define	BRICK_HQR	1
// samples dans .HQR
#define	SAMPLE_HQR	1
// midi music dans .HQR
#define	MIDI_HQR	1
// samples des FLAs dans .HQR
#define	SAMPLE_FLA_HQR	1

// tous fichiers dans même dir
#define	ONE_GAME_DIRECTORY	1

//path des ressources
#define	PATH_RESSOURCE		""

/*──────────────────────────────────────────────────────────────────────────*/
/*──────────────────────────────────────────────────────────────────────────*/

#include	<stdlib.h>
#include	<string.h>
#include	<stdio.h>
#pragma pack(push, 2)	/* every structure laid out as Watcom's /zp2 did */

#include 	"../lib386/lib_sys/adeline.h"
#include 	"../lib386/lib_sys/lib_sys.h"
#include 	"../lib386/lib_svga/lib_svga.h"
#include 	"../lib386/lib_3d/lib_3d.h"
#include 	"../lib386/lib_mix/lib_mix.h"
#include 	"../lib386/lib_samp/lib_wave.h"
#include 	"../lib386/lib_midi/lib_midi.h"
#include 	"../lib386/lib_cd/lib_cd.h"

#include 	"common.h"

/*---------------- macros ------------------*/

#ifdef	DEBUG_TOOLS

extern	ULONG	UsedHQMemory ;

#define	CHECK_MEMORY	\
	if( (Size_HQM_Memory-Size_HQM_Free) > UsedHQMemory )\
	{\
		UsedHQMemory = Size_HQM_Memory-Size_HQM_Free ;\
	}
#else

#define	CHECK_MEMORY	/* coucou */

#endif

/*---------------- CONSTANTE ------------------*/

#define	SIZE_CUBE_X	64
#define	SIZE_CUBE_Y	25
#define	SIZE_CUBE_Z	64

#define	SIZE_BRICK_XZ	512
#define	SIZE_BRICK_Y	256
#define	DEMI_BRICK_XZ	256
#define	DEMI_BRICK_Y	128

/*---------------- FENETRE ------------------*/

#define	VIEW_X0		-50
#define	VIEW_Y0		-30
#define	VIEW_X1		(LARGEUR_ECRAN+40)
#define	VIEW_Y1		(HAUTEUR_ECRAN+100)

/*──────────────────────────────────────────────────────────────────────────*/

#define	MAX_CLOVER_BOX		10

/*──────────────────────────────────────────────────────────────────────────*/
/* type objet pour affscene */

#define	TYPE_OBJ_3D		(1024*0)
#define	TYPE_FLAG_RED		(1024*1)
#define	TYPE_FLAG_YELLOW	(1024*2)
#define	TYPE_SHADOW		(1024*3)
#define	TYPE_OBJ_SPRITE		(1024*4)
#define	TYPE_ZONE_DEC		(1024*5)
#define	TYPE_EXTRA		(1024*6)

/*──────────────────────────────────────────────────────────────────────────*/
/*──────────────────────────────────────────────────────────────────────────*/
/*──────────────────────────────────────────────────────────────────────────*/

#define	FILE_3D_NORMAL		0
#define	FILE_3D_SPORTIF		1
#define	FILE_3D_AGRESSIF	2
#define	FILE_3D_DISCRET		3
#define	FILE_3D_PROTOPACK	4

#define	NO_BODY			255

#define	GEN_BODY_NORMAL		0
#define	GEN_BODY_TUNIQUE	1
#define	GEN_BODY_SABRE		2

#define	NO_ANIM			255

#define	GEN_ANIM_RIEN		0
#define	GEN_ANIM_MARCHE		1
#define	GEN_ANIM_RECULE		2
#define	GEN_ANIM_GAUCHE		3
#define	GEN_ANIM_DROITE		4
#define	GEN_ANIM_ENCAISSE	5
#define	GEN_ANIM_CHOC		6
#define	GEN_ANIM_TOMBE		7
#define	GEN_ANIM_RECEPTION	8
#define	GEN_ANIM_RECEPTION_2	9
#define	GEN_ANIM_MORT		10
#define	GEN_ANIM_ACTION		11
#define	GEN_ANIM_MONTE		12
#define	GEN_ANIM_ECHELLE	13
#define	GEN_ANIM_SAUTE		14
#define	GEN_ANIM_LANCE		15
#define	GEN_ANIM_CACHE		16
#define	GEN_ANIM_COUP_1		17
#define	GEN_ANIM_COUP_2		18
#define	GEN_ANIM_COUP_3		19
#define	GEN_ANIM_TROUVE		20
#define	GEN_ANIM_NOYADE		21
#define	GEN_ANIM_CHOC2		22
#define	GEN_ANIM_SABRE		23
#define	GEN_ANIM_DEGAINE	24

/*──────────────────────────────────────────────────────────────────────────*/
/*──────────────────────────────────────────────────────────────────────────*/
typedef	struct
{
	UBYTE	GenBody ;		// 0 à 254 mais je veux -1
	UBYTE	GenAnim ;
	UBYTE	NextGenAnim ;

	UBYTE	Col ;			/* brick en collision (inutile?) */

	UBYTE	*PtrAnimAction ;

	WORD	Sprite ;

	WORD	OffsetLabelTrack ;

// divers

	UBYTE	*PtrFile3D ;

// constantes

	WORD	OptionFlags ;		/* flag d'init 2 */
/* B*/	WORD	NbBonus ;		/* nb bonus to give */
/* B*/	WORD	Armure ;		/* resistance */
	WORD	CoulObj ;		/* couleur dominante de l'objet */

/* game infos */

	WORD	Body ; 			/* num body ou sprite dans la base */

	WORD	PosObjX ;		/* pos world en cours */
	WORD	PosObjY ;
	WORD	PosObjZ ;

	WORD	OldPosX ;		/* old pos world */
	WORD	OldPosY ;
	WORD	OldPosZ ;

	WORD	Xmin ;			/* ZV */
	WORD	Xmax ;
	WORD	Ymin ;
	WORD	Ymax ;
	WORD	Zmin ;
	WORD	Zmax ;

	WORD	Beta ;			/* angle en cours */

	WORD	SRot ;			/* vitesse de rotation */

	T_REAL_VALUE	RealAngle ;	/* valeur real time de rotation */
/* B*/	WORD		Move ;		/* type de deplacement */

	UBYTE		*PtrTrack ;	/* ptr track prog */
	WORD		OffsetTrack ;	/* offset dans la track */

	UBYTE		*PtrLife ;
	WORD		OffsetLife ;	/* offset dans la vie */

	WORD		Info ;		/* infos pour DoDir */
	WORD		Info1 ;
	WORD		Info2 ;
	WORD		Info3 ;

/* B*/	WORD	ObjCol ;		/* num obj en collision */
/* B*/	WORD	CarryBy ;

	WORD	ZoneSce ;		/* zone declenchement scenarique */
/* B*/	WORD	LabelTrack ;		/* dernier label de track */
/* B*/	WORD	MemoLabelTrack ;	/* memo dernier label de track */

	WORD	Flags ;			/* flags divers permanent */
	WORD	WorkFlags ;		/* flags de gestion */

/* B*/	WORD	HitBy ;			/* frappe par */

/* B*/	WORD	HitForce ;		/* si !=0 force de frappe anim */

/* B*/	WORD	LifePoint ;		/* point de vie en cours */

/* B*/	WORD	AnimStepBeta ;		/* step de rotation par anim */
	WORD	AnimStepX ;		/* step de dep par anim */
	WORD	AnimStepY ;
	WORD	AnimStepZ ;

	WORD	DoorWidth ;		// pour les DOOR peut reservir

	WORD	Anim ;			/* anim en cours */
/* B*/	WORD	Frame ;			/* frame en cours */
/* B*/	WORD	FlagAnim ;		/* type d'anim en cours (dans flags?) */

	UBYTE	CodeJeu ;		// brick spéciale sample ou action

}	T_OBJET ;

/*
typedef	struct
{
	UBYTE	Bit ;		}	T_FLAG ;
*/

#pragma pack(push, 1)
/*
 * FIXED: LBA.EXE reads a scene's track points where its data puts them,
 * after its zones, at an odd offset in the same 68 scenes, where reading
 * a structure of WORDs is undefined C. Packed to 1, as LbaWin and the
 * Classic pack every structure, the points keep their layout and may lie
 * at any address.
 */
typedef	struct
{
	WORD	X ;
	WORD	Y ;
	WORD	Z ;		}	T_TRACK ;
#pragma pack(pop)

#ifndef	DOS
/*
 * FEATURE: a place of a scene's data its scripts rewrite as they run,
 * which a save of the running scene keeps. Taken from LBA2.
 */
typedef	struct
{
	WORD	Size ;
	WORD	Offset ;	}	T_PATCH ;

/*
 * FEATURE: the two saves the game makes itself, the scene's as it starts
 * and the game's as Escape leaves it, which the lists of saves leave
 * out. Taken from LBA2.
 */
#define	AUTOSAVE_NAME		"AUTOSAVE"
#define	AUTOSAVE_FILENAME	PATH_RESSOURCE"autosave.lba"
#define	CURRENTSAVE_NAME	"CURRENT"
#define	CURRENTSAVE_FILENAME	PATH_RESSOURCE"current.lba"
#endif

/*
 * FEATURE: the Classic's 27 inputs, their bits in InputActions and
 * MyActions with GamePad, as SetInputBits gives them, under LBA2's
 * names where it has the input (SOURCES/INPUT.H). Taken from the
 * Classic 3.2.3.
 */
#define	I_UP		(1<<0)	// Forward
#define	I_DOWN		(1<<1)	// Backwards
#define	I_LEFT		(1<<2)	// Turn left
#define	I_RIGHT		(1<<3)	// Turn right
#define	I_ACTION_M	(1<<4)	// Behavior action
#define	I_RETURN	(1<<5)	// Center camera/Select
#define	I_COMPORTEMENT	(1<<6)	// Behavior menu
#define	I_THROW		(1<<7)	// Use weapon
#define	I_INVENTORY	(1<<8)	// Inventory
#define	I_ACTION_ALWAYS	(1<<9)	// Talk/Search
#define	I_MENUS		(1<<10)	// Menus
#define	I_HOLOMAP	(1<<11)	// Holomap
#define	I_PAUSE		(1<<12)	// Pause
#define	I_NORMAL	(1<<13)	// Normal Behavior
#define	I_SPORTIF	(1<<14)	// Sporty Behavior
#define	I_AGRESSIF	(1<<15)	// Aggressive Behavior
#define	I_DISCRET	(1<<16)	// Discreet Behavior
#define	I_ZOOM		(1<<17)	// Zoom On/Off
#define	I_OPTIONS	(1<<18)	// Options Menu
#define	I_WEAPON_1	(1<<19)	// Weapon 1
#define	I_WEAPON_2	(1<<20)	// Weapon 2
#define	I_PINGOUIN	(1<<21)	// Meca-Pinguin
#define	I_JETPACK	(1<<22)	// Proto-Pack On/Off
#define	I_HORN		(1<<23)	// Gawley's Horn
#define	I_CLOVER	(1<<24)	// Use a Clover
#define	I_PREVIOUS	(1<<25)	// Previous behavior
#define	I_NEXT		(1<<26)	// Next behavior

#define	I_COMPORTEMENTS	(I_NORMAL|I_SPORTIF|I_AGRESSIF|I_DISCRET)

#ifndef	DOS
/* FEATURE: Windows' virtual keys LBA2's list of saves reads with GamePad. Taken from LBA2. */
#define	VK_PRIOR	0x21	// Page Up
#define	VK_NEXT		0x22	// Page Down
#define	VK_END		0x23
#define	VK_HOME		0x24
#define	VK_DELETE	0x2E
/* FEATURE: the left Ctrl and Alt, the pad's LB and RB in its menus' table, a page in the list of saves. The port's own. */
#define	VK_LCONTROL	0xA2
#define	VK_LMENU	0xA4
#endif

#pragma pack(pop)
