#include 	"c_extern.h"

extern	char	*Version ;

extern	LONG	MixMusic  ;
extern	LONG	MaxVolume ;		// Max Music Volume if no Mixer
extern	UWORD	GameVolumeMenu[] ;
extern	UWORD	GameOptionMenu[] ;
#ifndef	DOS
extern	UWORD	GameQuitMenu[] ;
#endif
extern	LONG	FlecheForcee ;
#ifdef	CDROM
extern	LONG	FlagDisplayText ;
extern	UBYTE	*BufMemoSeek	;
#endif

ULONG	SpriteMem, SampleMem, AnimMem ;

#ifndef	DOS
LONG	EscTimer ;	// FEATURE: the clock Escape left the game at, which Resume Game puts back. Taken from LBA2.
#endif

//WORD	Lig=0 ;
/*══════════════════════════════════════════════════════════════════════════*/
#ifdef	DEBUG_TOOLS
/*══════════════════════════════════════════════════════════════════════════*/

ULONG	MemoMemory ;
ULONG	MemoDosMemory ;
ULONG	MemoMinDosMemory ;
ULONG	UsedHQMemory = 0 ;

UBYTE	NamePcxSave[256] ;
WORD	NumPcxSave = 0 ;

WORD	MinNbf = 1000 ;
WORD	MaxNbf = 0 ;

LONG	NbNbf = 0 ;
LONG	TotalNbf = 0 ;

/*══════════════════════════════════════════════════════════════════════════*/

void	AffDebugMenu()
{
	LONG	flag ;
	LONG	xm, ym ;
	WORD	select ;
	WORD	lig = 0 ;

	CoulText( 15, 0 ) ;

	Text( 0,lig+=9, "%FIsland: %d", Island ) ;
	Text( 0,lig+=9, "%FCube: %d", NumCube ) ;
	Text( 0,lig+=9, "%FChapter: %d", Chapitre ) ;

	Text( 0,lig+=10,"%FSceZoom: %d", SceZoom ) ;
	Text( 0,lig+=9, "%FFlagCredits: %d", FlagCredits ) ;
	Text( 0,lig+=9, "%FCmptMemoTimer: %d", CmptMemoTimerRef ) ;
	Text( 0,lig+=9, "%FNb Objs: %d", NbObjets ) ;
	Text( 0,lig+=9, "%FNb Bodys: %d", NbBodys ) ;
	Text( 0,lig+=9, "%FNb Zones: %d", NbZones ) ;
	Text( 0,lig+=9, "%fNb Tracks: %d", NbBrickTrack ) ;

	Text( 0,lig+=10,"%FNbFPS: %d", NbFramePerSecond ) ;
	Text( 0,lig+=9, "%FFree(K): %d", ((LONG)Malloc(-1L))/1024 ) ;

	Text( 0,lig+=10, "%FMemory at start: %d Ko", MemoMemory/1024 ) ;
	Text( 0,lig+=9,  "%FSize HQM_Memory: %d Ko", Size_HQM_Memory/1024 ) ;
	Text( 0,lig+=9,  "%FMax Used HQM_Memory: %d Ko", UsedHQMemory/1024 ) ;
}

/*══════════════════════════════════════════════════════════════════════════*/

void	CheckSavePcx()
{
	if( Key == K_F9 )
	{
		CopyScreen( Log, Screen ) ;
		strcpy( NamePcxSave, "LBA" ) ;
		strcat( NamePcxSave, itoa( NumPcxSave,"          ",10 ) ) ;
		AddExt( NamePcxSave, ".PCX" ) ;

		Save_Pcx( NamePcxSave, Screen, PtrPal ) ;

		NumPcxSave++ ;
		while( Key ) idle() ;
		FirstTime = TRUE ;
	}
}

#endif


/*══════════════════════════════════════════════════════════════════════════*
			  █    ██▄ █  █    ▀▀█▀▀ ██▀▀▀
			  ██   ██▀██  ██     ██  ▀▀▀▀█
			  ▀▀   ▀▀  ▀  ▀▀     ▀▀  ▀▀▀▀▀
 *══════════════════════════════════════════════════════════════════════════*/
/*──────────────────────────────────────────────────────────────────────────*/
void	InitGameLists()
{
	LONG	i ;

	ClearExtra() ;

	for( i=0; i<MAX_INCRUST_DISP; i++ )
	{
		ListIncrustDisp[i].Num = -1 ;
	}
	for( i=0; i<MAX_FLAGS_CUBE; i++ )
	{
		ListFlagCube[i] = 0 ;
	}
	for( i=0; i<MAX_FLAGS_GAME; i++ )
	{
		ListFlagGame[i] = 0 ;
	}
	for( i=0; i<MAX_INVENTORY; i++ )
	{
		ListFlagInventory[i] = 0 ;
	}
	for( i=0; i<4; i++ )
	{
		SampleAmbiance[i] = -1 ;
		SampleRepeat[i] = 1 ;
		SampleRnd[i] = 1 ;
	}
	for ( i = 0 ; i < MAX_HOLO_POS ; i++ )
	{
		TabHoloPos[i] = 0 ;
	}

	NbObjets = 0 ;
	NbBodys = 0 ;
	NbZones = 0 ;
	NbBrickTrack = 0 ;
}

/*══════════════════════════════════════════════════════════════════════════*/

void	InitGame( int argc, UBYTE *argv[] )
{
	WORD	i ;
	WORD	objselect = -1 ;
	WORD	xm, ym, zm ;
	T_OBJET	*ptrobj ;
	T_EXTRA	*ptrextra ;

/*-------------------------------------------------------------------------*/

	UnSetClip() ;

	AlphaLight = 896 ;
	BetaLight = 950 ;

	Init3DGame() ;
	InitGameLists() ;
	InitPerso() ;

	SceneStartX = 16*SIZE_BRICK_XZ ;
	SceneStartY = 24*SIZE_BRICK_Y ;
	SceneStartZ = 16*SIZE_BRICK_XZ ;

/*-------------------------------------------------------------------------*/
/* init FIRST scene files */

	NewCube = 0 ;
	NumCube = -1 ;

	FlagTheEnd = -1 ;
	MagicLevel = 0 ;
	MagicPoint = 0 ;
	NbGoldPieces = 0 ;
	NbLittleKeys = 0 ;
	Chapitre = 0 ;
	NbFourLeafClover = 2 ;
	NbCloverBox = 2 ;
	Weapon = 0 ;
	Island = 0	;
	Fuel = 0 ;
	NumPingouin = -1 ;
	FlagWater = FALSE ;
	NumObjFollow = NUM_PERSO ;
	SaveBeta = 0 ;
	SaveComportement = Comportement = C_NORMAL ;
#ifndef	DOS
	/*
	 * FIXED: LbaWin, DotEmu and the Classic set MemoComportement once,
	 * when the program starts, so that a behaviour kept when a game
	 * ended comes back at the next game's first SET_DIR 1 on Twinsen.
	 * It is emptied here, with the rest of the game.
	 */
	MemoComportement = -1 ;

	FlagAutoSave = FALSE ;		// les sauvegardes d'un premier affichage
	FlagCurrentSave = FALSE ;	// d'une partie finie avant lui
	RestartMusic = FALSE ;		// et la musique qui les attendait
	FlagPal = FALSE ;		// et sa palette
#endif

	if( argc == -1 )
	{
#ifndef	DOS
		/* FEATURE: with SaveAnywhere a save runs on from where it stood. Taken from LBA2. */
		FlagLoadGame = FlagSaveAnywhere ;
#endif
		LoadGame() ;

		if( SceneStartX == -1 )
		{
			FlagChgCube = 0 ;	// use startpos
		}
	}

	FadeToBlack( PtrPal ) ;
	Cls() ;
	Flip() ;
}

/*══════════════════════════════════════════════════════════════════════════*
     █    ██▄ █ ▀▀█▀▀ █▀▀▀█ █▀▀▀█ █▀▀▀▄ █   █ █▀▀▀▀ ▀▀█▀▀  █    █▀▀▀█ ██▄ █
     ██   ██▀██   ██  ██▀█▀ ██  █ ██  █ ██  █ ██      ██   ██   ██  █ ██▀██
     ▀▀   ▀▀  ▀   ▀▀  ▀▀  ▀ ▀▀▀▀▀ ▀▀▀▀  ▀▀▀▀▀ ▀▀▀▀▀   ▀▀   ▀▀   ▀▀▀▀▀ ▀▀  ▀
 *══════════════════════════════════════════════════════════════════════════*/
/*──────────────────────────────────────────────────────────────────────────*/

void	Introduction()
{
	// history text

#ifdef	CDROM
#ifndef	DOS
	/* FEATURE: the disk version leaves the CD's music aside. Taken from the floppy release. */
	if( !FlagDiskVersion )
#endif
	StopMusicCD() ;
//	FadeMusicMidi( 1 ) ;
#endif

#ifdef	DOS
	if( (NewCube == 0) AND (Chapitre == 0) )
#else
	/* FEATURE: with SaveAnywhere a new game alone plays the introduction. Taken from LBA2. */
	if( (NewCube == 0) AND (Chapitre == 0) AND (!FlagLoadGame) )
#endif
	{
#ifdef	CDROM
		LONG	memoflagdisplaytext ;

		memoflagdisplaytext = FlagDisplayText ;
		FlagDisplayText = TRUE ;
#endif

		Load_HQR( PATH_RESSOURCE"ress.hqr", Screen, RESS_TWINSUN_PCR ) ;
		windowpicture( Screen ) ;
		CopyScreen( Screen, Log ) ;
		Load_HQR( PATH_RESSOURCE"ress.hqr", PalettePcx, RESS_TWINSUN_PAL ) ;
		Flip() ;
		FadeToPal( PalettePcx ) ;

		FlagMessageShade = FALSE ;
		FlecheForcee = TRUE ;
		InitDial( 2 ) ;
		BigWinDial() ;
		TestCoulDial( 15 ) ;

		Dial( 150 ) ;
		/* FEATURE: TestKeyEsc, Escape or with GamePad the Classic's Menus input. Taken from the Classic 3.2.3. */
		if( TestKeyEsc() )	goto fin_intro ;

		SetBlackPal() ;
		Load_HQR( PATH_RESSOURCE"ress.hqr", Screen, RESS_INTRO_2_PCR ) ;
		windowpicture( Screen ) ;
		CopyScreen( Screen, Log ) ;
		Load_HQR( PATH_RESSOURCE"ress.hqr", PalettePcx, RESS_INTRO_2_PAL ) ;
		Flip() ;
		Palette( PalettePcx ) ;
		/*
		 * FIXED: SetBlackPal set FlagBlackPal, which this picture's
		 * Palette leaves saying black, so that the fade after the
		 * picture cut to black at once. It is cleared, as FadeToPal
		 * clears it.
		 */
#ifdef	FIXES
		FlagBlackPal = FALSE ;
#endif

		Dial( 151 ) ;
		if( TestKeyEsc() )	goto fin_intro ;

		SetBlackPal() ;
		Load_HQR( PATH_RESSOURCE"ress.hqr", Screen, RESS_INTRO_3_PCR ) ;
		windowpicture( Screen ) ;
		CopyScreen( Screen, Log ) ;
		Load_HQR( PATH_RESSOURCE"ress.hqr", PalettePcx, RESS_INTRO_3_PAL ) ;
		Flip() ;
		Palette( PalettePcx ) ;
		/*
		 * FIXED: SetBlackPal set FlagBlackPal, which this picture's
		 * Palette leaves saying black, so that the fade after the
		 * picture cut to black at once. It is cleared, as FadeToPal
		 * clears it.
		 */
#ifdef	FIXES
		FlagBlackPal = FALSE ;
#endif

		FlecheForcee = FALSE ;
		Dial( 152 ) ;

fin_intro:
		FlecheForcee = FALSE ;
		NormalWinDial() ;
		FlagMessageShade = TRUE ;
		FadeToBlack( PalettePcx ) ;
		Cls() ;
		Flip() ;

		// fla du rêve
		// fm ! toujours
		PlayMidiFile( 1 ) ;

		PlayAnimFla( "INTROD" ) ;

		SetBlackPal() ;
		Cls() ;
		Flip() ;
#ifdef	CDROM
		FlagDisplayText = memoflagdisplaytext ;
#endif
	}
}

#ifndef	DOS
/*
 * FEATURE: the inventory's objects as LbaWin's shortcuts use them, the
 * Classic's functions of the inventory's cases (TLBA1C.exe 0x420980 to
 * 0x420b6f). Taken from the Classic 3.2.3.
 */

/* ProtopackOnOff is TLBA1C.exe 0x420980: the protopack put on or away, its hum stopped. */
void	ProtopackOnOff()
{
	ListObjet[NUM_PERSO].GenBody = ListFlagGame[FLAG_MEDAILLON] ? GEN_BODY_NORMAL : GEN_BODY_TUNIQUE ;
	if( Comportement == C_PROTOPACK )
	{
		SetComportement( C_NORMAL ) ;
		HQ_StopOneSample( 156 ) ;
	}
	else
	{
		SetComportement( C_PROTOPACK ) ;
	}
	Weapon = 0 ;
}

/* LaunchMecaPingouin is TLBA1C.exe 0x4209d0: the Meca-Pinguin put down before Twinsen. */
void	LaunchMecaPingouin()
{
	T_OBJET	*ptrobj ;

	ptrobj = &ListObjet[NumPingouin] ;
	Rotate( 0,800, ListObjet[NUM_PERSO].Beta ) ;
	ptrobj->PosObjX = ListObjet[NUM_PERSO].PosObjX + X0 ;
	ptrobj->PosObjY = ListObjet[NUM_PERSO].PosObjY ;
	ptrobj->PosObjZ = ListObjet[NUM_PERSO].PosObjZ + Y0 ;
	ptrobj->Beta = ListObjet[NUM_PERSO].Beta ;
	if( CheckValidObjPos( NumPingouin ) )
	{
		ptrobj->GenBody = NO_BODY ;
		ptrobj->LifePoint = 50 ;
		InitBody( GEN_BODY_NORMAL, NumPingouin ) ;
		ptrobj->WorkFlags &= ~OBJ_DEAD ;
		ptrobj->Col = 0 ;
		InitRealAngleConst(	ptrobj->Beta,
					ptrobj->Beta,
					ptrobj->SRot,
					&ptrobj->RealAngle ) ;
		ListFlagGame[FLAG_MECA_PINGOUIN] = 0 ;
		PokeULong( &ptrobj->Info, TimerRef + 30 * 50 ) ;
	}
}

/*
 * UseClover is TLBA1C.exe 0x420a90: a clover's life and magic, but for
 * the magic of level 4 it gives in New Game+, a mode the port leaves to
 * the Classic.
 */
void	UseClover()
{
	if( (ListObjet[NUM_PERSO].LifePoint < 50)
	AND (NbFourLeafClover != 0) )
	{
		NbFourLeafClover-- ;
		MagicPoint = MagicLevel * 20 ;
		ListObjet[NUM_PERSO].LifePoint = 50 ;
		InitIncrustDisp( INCRUST_OBJ,
				 FLAG_CLOVER,
				 0, 0,
				 0, 0, 3 ) ;
	}
}

/* UseMagicBall is TLBA1C.exe 0x420b00: the magic ball in the saber's place. */
void	UseMagicBall()
{
	if( Weapon == 1 )
	{
		InitBody( GEN_BODY_NORMAL, NUM_PERSO ) ;
	}
	Weapon = 0 ;
}

/* UseMagicSaber is TLBA1C.exe 0x420b20: the saber drawn. */
void	UseMagicSaber()
{
	if( ListObjet[NUM_PERSO].GenBody != GEN_BODY_SABRE )
	{
		if( Comportement == C_PROTOPACK )
		{
			SetComportement( C_NORMAL ) ;
		}
		InitBody( GEN_BODY_SABRE, NUM_PERSO ) ;
		InitAnim( GEN_ANIM_DEGAINE, ANIM_THEN, GEN_ANIM_RIEN, NUM_PERSO ) ;
	}
	Weapon = 1 ;
}

/*
 * FEATURE: LbaWin's shortcuts, the Classic's inputs 19 to 24, each as
 * the inventory's object chosen, in the Classic's order: its MainLoop
 * (TLBA1C.exe 0x420f5b) tries the protopack, the Meca-Pinguin, a
 * clover, the magic ball, the saber and the horn, the first held
 * ending the try, and takes the frame's keys back. Taken from LbaWin
 * 0.7.8 and the Classic 3.2.3.
 */
void	UseShortcuts()
{
	ULONG	input = 0 ;

	if( MyActions & I_JETPACK )
	{
		if( ListFlagGame[12] AND !ListFlagGame[FLAG_CONSIGNE] )
		{
			ProtopackOnOff() ;
			InventoryAction = 12 ;
			input = I_JETPACK ;
		}
	}
	else if( MyActions & I_PINGOUIN )
	{
		if( ListFlagGame[FLAG_MECA_PINGOUIN] AND !ListFlagGame[FLAG_CONSIGNE] )
		{
			LaunchMecaPingouin() ;
			InventoryAction = FLAG_MECA_PINGOUIN ;
			input = I_PINGOUIN ;
		}
	}
	else if( MyActions & I_CLOVER )
	{
		if( ListFlagGame[FLAG_CLOVER] )
		{
			UseClover() ;
			InventoryAction = FLAG_CLOVER ;
			input = I_CLOVER ;
		}
	}
	else if( MyActions & I_WEAPON_1 )
	{
		if( ListFlagGame[FLAG_BALLE_MAGIQUE] AND !ListFlagGame[FLAG_CONSIGNE] )
		{
			UseMagicBall() ;
			InventoryAction = FLAG_BALLE_MAGIQUE ;
			input = I_WEAPON_1 ;
		}
	}
	else if( MyActions & I_WEAPON_2 )
	{
		if( ListFlagGame[FLAG_SABRE_MAGIQUE] AND !ListFlagGame[FLAG_CONSIGNE] )
		{
			UseMagicSaber() ;
			InventoryAction = FLAG_SABRE_MAGIQUE ;
			input = I_WEAPON_2 ;
		}
	}
	else if( MyActions & I_HORN )
	{
		if( ListFlagGame[FLAG_TROMPE] AND !ListFlagGame[FLAG_CONSIGNE] )
		{
			InventoryAction = FLAG_TROMPE ;
			input = I_HORN ;
		}
	}
	if( input )
	{
		MyKey = 0 ;
		Key = 0 ;
		KeyVk = 0 ;
		MyActions = 0 ;
		/*
		 * FIXED: TLBA1C.exe releases the shortcut's keys there
		 * (ReleaseInputs), which their repeats press again, so that a
		 * shortcut held fires at each repeat: the protopack goes on and
		 * off while J is held. This keeps the input out until its
		 * release.
		 */
		ReadInputs( input ) ;
	}
}
#endif

/*══════════════════════════════════════════════════════════════════════════*
	     █▄ ▄█ █▀▀▀█  █    ██▄ █       █     █▀▀▀█ █▀▀▀█ █▀▀▀█
	     ██▀ █ ██▀▀█  ██   ██▀██       ██    ██  █ ██  █ ██▀▀▀
	     ▀▀  ▀ ▀▀  ▀  ▀▀   ▀▀  ▀ ▀▀▀▀▀ ▀▀▀▀▀ ▀▀▀▀▀ ▀▀▀▀▀ ▀▀
 *══════════════════════════════════════════════════════════════════════════*/
/*──────────────────────────────────────────────────────────────────────────*/

LONG	MainLoop()
{
	WORD	i ;
	WORD	objselect = -1 ;
	WORD	xm, ym, zm ;
	T_OBJET	*ptrobj ;
	T_EXTRA	*ptrextra ;
	LONG	memoflagdisplaytext ;
	ULONG	timeralign ;
#ifdef	FIXES
	WORD	returnheld = FALSE ;
#endif
#ifndef	DOS
	LONG	choice ;
#endif

	FirstTime = TRUE ;
#ifdef	DOS
	FlagFade = TRUE ;
#else
	/*
	 * FEATURE: with SaveAnywhere, the main menu's Resume Game enters the
	 * loop again where Escape left it (EscTimer): the game's clock put
	 * back, its music resumed and its actors' loops played on, the scene
	 * drawn whole without the fade of a scene's start. Taken from LBA2.
	 */
	if( EscTimer )
	{
		TimerRef = EscTimer ;
		ResumeMusic() ;
		HQ_RestoreSamples() ;	// les boucles reprises
	}
	else	FlagFade = TRUE ;

	EscTimer = 0 ;
#endif

/*-------------------------------------------------------------------------*/

	/* vitesse de chute propor pour tous les objets */
	InitRealValue( 0, -256, 5, &RealFalling ) ;
	timeralign = TimerRef ;

/*-------------------------------------------------------------------------*/

	while( TRUE )
	{
startloop:


//		while( TimerRef == timeralign ) ;
//		timeralign = TimerRef ;
		if( NbFramePerSecond > 500 )	Vsync() ;
		framesync() ;


/*		CoulText( 15, 0 ) ;
		Text( 0,0, "%FTimerRef: %l", TimerRef ) ;	*/

/*-------------------------------------------------------------------------*/
		if( NewCube != -1 )
		{
			ChangeCube() ;
		}

#ifdef	DEMO
		if( NumCube == 3 )	return 2 ;
#endif

/*-------------------------------------------------------------------------*/

		LastFire = MyFire ;

		MyJoy = Joy		;
		MyFire = Fire ; //& ~32 ;
		MyKey = Key ;
#ifndef	DOS
		MyActions = InputActions ;
#endif

/*-------------------------------------------------------------------------*/
/* gestion clavier */	/* tools */

#ifdef	DEBUG_TOOLS

		if( MyKey == K_C )
		{
			ClearZoneSce() ;
		}

		if( MyKey == K_T )
		{
			TimerRef += 10 ;
		}

		if( MyKey == K_I )
		{
			AffDebugMenu() ;
		}

		if( MyKey == K_F11 )
		{
			AsciiMode ^= 1 ;
			while( Key ) idle() ;
		}

		if( MyKey == K_W )
		{
			if( MagicBall != -1 )
			{
				ListObjet[NUM_PERSO].PosObjX = ListExtra[MagicBall].PosX ;
				ListObjet[NUM_PERSO].PosObjY = ListExtra[MagicBall].PosY ;
				ListObjet[NUM_PERSO].PosObjZ = ListExtra[MagicBall].PosZ ;
			}
		}

		CheckSavePcx() ;

//CoulText( 15,0 ) ;
//Text( 0,472, "%F%l ", (LONG)NbFramePerSecond ) ;

#endif	// debug tools

/*-------------------------------------------------------------------------*/
/* gestion clavier */	/* game */

	if( FlagCredits )
	{
#ifdef	CDROM
#ifndef	DOS
		/*
		 * FEATURE: with MusicTracks: Midi, and in the floppy release's
		 * play, the credits play tune 9 from the XMIDI once the tune
		 * before has ended, as in the disk version. Taken from the disk
		 * version.
		 */
		if( (MusicTracks == TRACKS_MIDI) OR FlagDiskVersion )
		{
			if( !IsMidiPlaying() )	PlayMidiFile( 9 ) ;
		}
		else
#endif
		if( GetMusicCD() != 8 )	PlayCdTrack( 8 ) ;
#else
		if( !IsMidiPlaying() )	PlayMidiFile( 9 ) ;
#endif
		if( Key OR Joy OR Fire )
		{
//			FlagCredits = FALSE ;
			break ;
		}
	}
	else
#ifdef	DOS
	if( !FlagFade )
#else
	/*
	 * FIXED: a scene come in without a fade (LbaWinSettings's 0x10)
	 * reads the keys before its first frame is drawn, where S, F8 and
	 * Escape would save or show the scene left. The keys wait for that
	 * frame, as they wait for a fade in.
	 */
	if( !FlagFade AND !FlagPal )
#endif
	{
#ifndef	DOS
		/*
		 * FEATURE: with SaveAnywhere, Escape leaves the loop for LBA2's
		 * main menu over the game (MainGameMenu), the music paused and
		 * the clock kept (EscTimer), the game to be saved while Twinsen
		 * is alive and seen, outside the end (SavingEnable). Taken from
		 * LBA2.
		 */
		if( ((MyKey == K_ESC) OR MyMenus()) AND FlagSaveAnywhere )
		{
			TestRestoreModeSVGA( TRUE ) ;
			PauseMusic() ;
			EscTimer = TimerRef ;

			if( (ListObjet[NUM_PERSO].LifePoint > 0)
			AND (ListObjet[NUM_PERSO].Body != -1)
			AND (!(ListObjet[NUM_PERSO].Flags&INVISIBLE))
			AND !PLAY_THE_END )
			{
				SavingEnable = TRUE ;
			}
			else
			{
				SavingEnable = FALSE ;
			}
			break ;
		}
#endif
		/*
		 * FEATURE: with GamePad Escape or the Menus input asks to quit,
		 * the behaviours', the holomap's, the pause's, the zoom's and the
		 * options' inputs in their keys' place, as the Classic's MainLoop
		 * tests them (TLBA1C.exe 0x420b70), the behaviours' showing the
		 * 1994 behaviour menu, where the Classic's show the behaviour's
		 * name alone. Taken from the Classic 3.2.3.
		 */
		if( ((MyKey == K_ESC) OR MyMenus())
		AND (ListObjet[NUM_PERSO].LifePoint > 0)
		AND (ListObjet[NUM_PERSO].Body != -1)
		AND (!(ListObjet[NUM_PERSO].Flags&INVISIBLE))
		)
		{
			// confirmation sortie
			TestRestoreModeSVGA( TRUE ) ;
#ifndef	DOS
			/*
			 * FEATURE: with GamePad the music rests under the quit menu
			 * and plays on where it stood when the game goes on, or gives
			 * way to the options' after Option menu, as the Classic's
			 * MainLoop pauses it around QuitMenu (PauseSystem and
			 * ResumeSystem, TLBA1C.exe 0x426990 and 0x4269e0). Taken from
			 * the Classic 3.2.3.
			 */
			if( FlagGamePad )	PauseMusic() ;
#endif
			SaveTimer() ;

			if( QuitMenu() )
			{
				RestoreTimer() ;
				AffScene( TRUE ) ;

				SaveTimer() ;
				SaveGame() ;
				RestoreTimer() ;
				break ;
			}
			else
			{
#ifndef	DOS
				if( FlagGamePad AND !(MyActions & I_OPTIONS) )	ResumeMusic() ;
#endif
				RestoreTimer() ;
				AffScene( TRUE ) ;
			}
		}

#ifndef	DOS
		/*
		 * FEATURE: with SaveAnywhere, S and F8 open the list of saves to
		 * save the game into, where the scene may be saved, and L the
		 * list of saves to load, as LBA2's F2 or S and F3 or L do. Each
		 * list loads the system's texts as LBA2's does, the island's put
		 * back after, and sets the actors' loops aside, as the screens
		 * over the game do, where LBA2 fades every sample out and pauses
		 * it. A key the player bound acts as its input alone. Taken from
		 * LBA2.
		 */
		if( ((MyKey == K_S) OR (MyKey == K_F8))
		AND FlagSaveAnywhere
		AND !LastKeyBound()
		AND (ListObjet[NUM_PERSO].LifePoint > 0)
		AND (ListObjet[NUM_PERSO].Body != -1)
		AND (!(ListObjet[NUM_PERSO].Flags&INVISIBLE))
		AND !PLAY_THE_END )
		{
			LONG	memoflagspeak = FlagSpeak ;

			TestRestoreModeSVGA( TRUE ) ;
			SaveTimer() ;

			if( TakeSaveGame() )	// la scène sans menu dessus
			{
				CopyScreen( Log, Screen ) ;
				HQ_SaveSamples() ;	// les boucles mises de côté

				FlagSpeak = FALSE ;
				SetInputContext( 1 ) ;	// FEATURE: the pad's keys the menus' (SetInputContext) in LBA2's list, as in the Classic's menus. The port's own.
				if( ChoosePlayerName( 42|0x4000, FALSE, TRUE ) == 2 )
				{
					if( !WriteSaveGame( TRUE ) )	SaveGame() ;
				}
				SetInputContext( 0 ) ;
				FlagSpeak = memoflagspeak ;

				InitDial( START_FILE_ISLAND+Island ) ;
				HQ_RestoreSamples() ;	// et reprises
			}

			RestoreTimer() ;
			AffScene( TRUE ) ;
		}

		if( (MyKey == K_L)
		AND FlagSaveAnywhere
		AND !LastKeyBound() )
		{
			LONG	memoflagspeak = FlagSpeak ;

			TestRestoreModeSVGA( TRUE ) ;
			SaveTimer() ;

			CopyScreen( Log, Screen ) ;
			HQ_SaveSamples() ;	// les boucles mises de côté

			FlagSpeak = FALSE ;
			SetInputContext( 1 ) ;	// FEATURE: the pad's keys the menus' (SetInputContext) in LBA2's list, as in the Classic's menus. The port's own.
			choice = ChoosePlayerName( 41|0x4000, FALSE, FALSE ) ;
			SetInputContext( 0 ) ;
			FlagSpeak = memoflagspeak ;

			if( !choice )	HQ_RestoreSamples() ;	// et reprises

			RestoreTimer() ;

			if( choice )	// charger une partie
			{
				ZoomSaveX = 240 ;
				ZoomSaveY = 10 ;
				InitGame( -1, NULL ) ;
				Introduction() ;
				/*
				 * FEATURE: L enters the loop as the menus' loads do,
				 * with the fade in that ZoomSavedGame's growth out of
				 * the save's picture replaces, which ChangeCube gives
				 * with LbaWinSettings's 0x10 alone. The port's own.
				 */
				FlagFade = TRUE ;
				goto startloop ;
			}

			InitDial( START_FILE_ISLAND+Island ) ;
			AffScene( TRUE ) ;
		}

#endif
		if( MyInput( K_F6, I_OPTIONS ) )		// options menu
		{
			LONG	memoflagspeak = FlagSpeak ;

			SaveTimer() ;
			TestRestoreModeSVGA( TRUE ) ;
#ifdef	FIXES
			HQ_SaveSamples() ;	// les boucles mises de côté
#else
			HQ_StopSample();
#endif
			GameOptionMenu[5] = 15 ; // retour au jeu

			FlagSpeak = FALSE ;
			InitDial( 0 )	;	//	SYS

			SetInputContext( 1 ) ;	// FEATURE: the pad's keys the menus' (SetInputContext), as the Classic's InGameOptions sets them. Taken from the Classic 3.2.3.
			OptionsMenu() ;
			SetInputContext( 0 ) ;

			FlagSpeak = memoflagspeak ;
#ifndef	DOS
			/*
			 * FIXED: the Classic puts back the voices' state it held
			 * off around its options, so that voices turned off on
			 * its language page speak on, in English, and voices
			 * turned on stay silent, until the next start. The
			 * voices are read again as the page wrote them.
			 */
			ReadLanguage() ;
#endif
			InitDial( START_FILE_ISLAND+Island )	;

			// rustine scenarique pour twinsun cafe et credits

			if( NumCube == 80 )
			{
				if( ListFlagGame[90] == 1 )
				{
#ifdef	CDROM
#ifndef	DOS
					/*
					 * FEATURE: with MusicTracks: Midi, and in the
					 * floppy release's play, the café leaves the
					 * music as it is, as in the disk version. Taken
					 * from the disk version.
					 */
					if( (MusicTracks != TRACKS_MIDI) AND (!FlagDiskVersion) )
#endif
					PlayCdTrack( 8 ) ;	// funkyrock
#endif
				}
				else
				{
					PlayMusic( CubeJingle ) ;
				}
			}
			else
			{
				PlayMusic( CubeJingle ) ;
			}

#ifdef	FIXES
			HQ_RestoreSamples() ;	// les boucles reprises
#endif

			RestoreTimer() ;
			AffScene( TRUE ) ;
		}

		InventoryAction = -1 ;
		if( (MyFire & F_SHIFT)
		AND (ListObjet[NUM_PERSO].Body != -1)
		AND (ListObjet[NUM_PERSO].Move == MOVE_MANUAL) )
		{
			SaveTimer() ;
			TestRestoreModeSVGA( TRUE ) ;
			Inventory() ;
			/*
			 * FIXED: LBA.EXE acts on the object chosen at the clock
			 * the inventory held, so that the time it was open counts
			 * in what the choice times: the clover's picture and the
			 * Meca-Penguin's 30 seconds last that much longer. The
			 * clock is given back and held again, as the list of
			 * places does. Taken from DotEmu's Android 1.06.
			 */
#ifdef	FIXES
			RestoreTimer() ;
			SaveTimer() ;
#endif
			switch( InventoryAction )
			{
			case 0:	// holomap
				HoloMap() ;
				FlagFade = TRUE ;
				break ;

			case 1: // balle magique
				if( Weapon == 1 )
				{
					InitBody( GEN_BODY_NORMAL, NUM_PERSO ) ;
				}
				Weapon = 0 ;
				break ;

			case 2:	// sabre magique
				if( ListObjet[NUM_PERSO].GenBody != GEN_BODY_SABRE )
				{
					if( Comportement == C_PROTOPACK )
					{
						SetComportement( C_NORMAL ) ;
					}
					// anim degaine sabre
					InitBody( GEN_BODY_SABRE, NUM_PERSO ) ;
					InitAnim( GEN_ANIM_DEGAINE, ANIM_THEN, GEN_ANIM_RIEN, NUM_PERSO ) ;
				}
				Weapon = 1 ;
				break ;

			case 5: // livre de bû

				FadeToBlack( PtrPal ) ;
				Load_HQR( PATH_RESSOURCE"ress.hqr", Screen, RESS_TWINSUN_PCR ) ;
				windowpicture( Screen ) ;
				CopyScreen( Screen, Log ) ;
				Load_HQR( PATH_RESSOURCE"ress.hqr", PalettePcx, RESS_TWINSUN_PAL ) ;
				Flip() ;
				FadeToPal( PalettePcx ) ;

				InitDial( 2 ) ;

				FlagMessageShade = FALSE ;
				BigWinDial() ;
				TestCoulDial( 15 ) ;
#ifdef	CDROM
				memoflagdisplaytext = FlagDisplayText ;
				FlagDisplayText = TRUE ;
#endif
				Dial( 161 ) ;
#ifdef	CDROM
				FlagDisplayText = memoflagdisplaytext ;
#endif
				NormalWinDial() ;
				FlagMessageShade = TRUE ;
				InitDial( START_FILE_ISLAND+Island ) ;
				FadeToBlack( PalettePcx ) ;
				Cls() ;
				Flip() ;
				FlagFade = TRUE ;
				break ;

			case 12: // protopack
				if( ListFlagGame[FLAG_MEDAILLON] )
				{
					ListObjet[NUM_PERSO].GenBody = GEN_BODY_NORMAL ;  // avec médaillon
				}
				else
				{
					ListObjet[NUM_PERSO].GenBody = GEN_BODY_TUNIQUE ; // sans médaillon
				}
				if( Comportement == C_PROTOPACK )
				{
					SetComportement( C_NORMAL ) ;
				}
				else
				{
					SetComportement( C_PROTOPACK ) ;
				}
				Weapon = 0 ; // balle magique
				break ;

			case 14: // meca pingouin
				ptrobj = &ListObjet[NumPingouin] ;

				Rotate( 0,800, ListObjet[NUM_PERSO].Beta ) ;

				ptrobj->PosObjX = ListObjet[NUM_PERSO].PosObjX + X0 ;
				ptrobj->PosObjY = ListObjet[NUM_PERSO].PosObjY ;
				ptrobj->PosObjZ = ListObjet[NUM_PERSO].PosObjZ + Y0 ;

				ptrobj->Beta = ListObjet[NUM_PERSO].Beta ;

				if( CheckValidObjPos( NumPingouin ) )
				{
					ptrobj->LifePoint = 50 ;
					ptrobj->GenBody = NO_BODY ;
					InitBody( GEN_BODY_NORMAL, NumPingouin ) ;

					ptrobj->WorkFlags &= ~OBJ_DEAD ;
					ptrobj->Col = 0 ;

					InitRealAngleConst(	ptrobj->Beta,
								ptrobj->Beta,
								ptrobj->SRot,
								&ptrobj->RealAngle ) ;

					PokeULong( &ptrobj->Info, TimerRef + 30 * 50 ) ;

					ListFlagGame[FLAG_MECA_PINGOUIN] = 0 ; // a plus
				}

				break ;

			case 27: // four leaf clover
				if( ListObjet[NUM_PERSO].LifePoint < 50 )
				{
					if( NbFourLeafClover != 0 )
					{
						NbFourLeafClover-- ;

						MagicPoint = MagicLevel * 20 ;
						ListObjet[NUM_PERSO].LifePoint = 50 ;

						// mettre aff des barres de point
						InitIncrustDisp( INCRUST_OBJ,
								 FLAG_CLOVER,
								 0, 0,
								 0, 0, 3 ) ;
					}
				}
				break ;

			case 26: // liste emplacements
				{
					LONG	memoflagspeak = FlagSpeak ;

					RestoreTimer() ;
					AffScene( TRUE ) ;
					SaveTimer() ;
					FlagSpeak = FALSE ;
					InitDial( 2 ) ;
					BigWinDial() ;
					TestCoulDial( 15 ) ;
					Dial( 162 ) ;
					NormalWinDial() ;
					FlagSpeak = memoflagspeak ;
					InitDial( START_FILE_ISLAND+Island ) ;
					/*
					 * FIXED: LBA.EXE goes back to the game with the
					 * key that closed the list still down, so that
					 * the next frame takes Space for Twinsen's
					 * action and Escape for the quit menu. This
					 * waits for every key's release but the
					 * arrows', as the quit menu's Continue does.
					 */
#ifdef	FIXES
					while( Key OR Fire ) idle() ;
#endif
				}
				break ;
			}
			RestoreTimer() ;
			AffScene( TRUE ) ;
		}
#ifndef	DOS
		/*
		 * FEATURE: with GamePad the shortcuts where the inventory is not
		 * asked, as the Classic's MainLoop chains them after its Shift
		 * (TLBA1C.exe 0x420f5b). Taken from the Classic 3.2.3.
		 */
		else if( FlagGamePad
		AND (ListObjet[NUM_PERSO].Body != -1)
		AND (ListObjet[NUM_PERSO].Move == MOVE_MANUAL) )
		{
			UseShortcuts() ;
		}
#endif

		if( (MyFire & F_CTRL)
		AND (ListObjet[NUM_PERSO].Body != -1)
		AND (ListObjet[NUM_PERSO].Move == MOVE_MANUAL) )
		{
			SaveTimer() ;
			TestRestoreModeSVGA( TRUE ) ;
#ifdef	FIXES
			MenuComportement( TRUE ) ;
#else
			MenuComportement() ;
#endif
			RestoreTimer() ;
			AffScene(TRUE) ;
		}

		if( (MyKey >= K_F1) AND (MyKey <= K_F4)
#ifndef	DOS
		AND !FlagGamePad
#endif
		AND (ListObjet[NUM_PERSO].Body != -1)
		AND (ListObjet[NUM_PERSO].Move == MOVE_MANUAL) )
		{
			SaveTimer() ;
			TestRestoreModeSVGA( TRUE ) ;
			SetComportement( C_NORMAL + MyKey - K_F1 ) ;
#ifdef	FIXES
			MenuComportement( FALSE ) ;
#else
			MenuComportement() ;
#endif
			RestoreTimer() ;
			AffScene(TRUE) ;
		}
#ifndef	DOS
		/*
		 * FEATURE: with GamePad the previous and the next behaviour, the
		 * protopack's next the normal one, its name shown a second, and
		 * the six behaviours' inputs kept out until their release, as
		 * the Classic's MainLoop takes them (TLBA1C.exe 0x4210f7), the
		 * four behaviours' showing the 1994 behaviour menu, where the
		 * Classic's show the behaviour's name alone. Taken from the
		 * Classic 3.2.3.
		 */
		if( FlagGamePad
		AND (MyActions & (I_COMPORTEMENTS|I_PREVIOUS|I_NEXT))
		AND (ListObjet[NUM_PERSO].Body != -1)
		AND (ListObjet[NUM_PERSO].Move == MOVE_MANUAL) )
		{
			SaveTimer() ;
			TestRestoreModeSVGA( TRUE ) ;
			if( MyActions & I_COMPORTEMENTS )
			{
				SetComportement( ComportementInput( MyActions ) ) ;
				MenuComportement( FALSE ) ;
				RestoreTimer() ;
				AffScene(TRUE) ;
			}
			else
			{
				WORD	comportement ;

				comportement = StepComportement( MyActions ) ;
				SetComportement( comportement ) ;
				RestoreTimer() ;
				InitIncrustComportement( comportement ) ;
				AffScene(TRUE) ;
			}
			ReadInputs( I_COMPORTEMENTS|I_PREVIOUS|I_NEXT ) ;
		}
#endif

		/*
		 * FIXED: LBA.EXE recentres the camera and redraws the whole
		 * scene, the clock held, on every frame that Return is held,
		 * so that the world all but stops, and DoDir takes Return for
		 * a key held, which keeps Twinsen's last move. It recentres
		 * once a press and keeps the key out of MyFire while it is
		 * held, as LbaWin, DotEmu and the Classic clear Return in
		 * MyFire and Fire after the recentring. Fire keeps it, so that
		 * its release ends the press: LbaWin's keyboard gives Return
		 * no repeat, where the port's repeats it.
		 */
		if( MyFire & F_RETURN )	/* recentre sur perso */
		{
			if( !CameraZone ) /* si pas camera forcée */
			{
#ifdef	FIXES
				if( !returnheld )
				{
					returnheld = TRUE ;
					StartXCube = ((ListObjet[NumObjFollow].PosObjX+DEMI_BRICK_XZ)/SIZE_BRICK_XZ) ;
					StartYCube = ((ListObjet[NumObjFollow].PosObjY+SIZE_BRICK_Y)/SIZE_BRICK_Y) ;
					StartZCube = ((ListObjet[NumObjFollow].PosObjZ+DEMI_BRICK_XZ)/SIZE_BRICK_XZ) ;
					FirstTime = TRUE ;
				}
				MyFire &= ~F_RETURN ;
			}
		}
		else	returnheld = FALSE ;
#else
				StartXCube = ((ListObjet[NumObjFollow].PosObjX+DEMI_BRICK_XZ)/SIZE_BRICK_XZ) ;
				StartYCube = ((ListObjet[NumObjFollow].PosObjY+SIZE_BRICK_Y)/SIZE_BRICK_Y) ;
				StartZCube = ((ListObjet[NumObjFollow].PosObjZ+DEMI_BRICK_XZ)/SIZE_BRICK_XZ) ;
				FirstTime = TRUE ;
			}
		}
#endif

		if( MyInput( K_H, I_HOLOMAP )
		AND (ListFlagGame[FLAG_HOLOMAP] == 1)
		AND (ListFlagGame[FLAG_CONSIGNE] == 0) )
		{
			SaveTimer() ;
			TestRestoreModeSVGA( TRUE ) ;
			HoloMap() ;
			FlagFade = TRUE ;
			RestoreTimer() ;
			AffScene(TRUE) ;
		}

		if( MyInput( K_P, I_PAUSE ) )
		{
			WavePause() ;
			SaveTimer() ;
			if( !FlagMCGA )
			{
				CoulFont( 15 ) ;
				Font( 5,446, "Pause" ) ;
				CopyBlockPhys( 5,446,100,479 ) ;
			}
			/*
			 * FEATURE: KeyHeld and PauseWait, with GamePad the Classic's
			 * Key and the Pause input, which ends its pause, then the
			 * frame's keys taken back. Taken from the Classic 3.2.3.
			 */
			while( KeyHeld() ) idle() ;
			while( PauseWait() ) idle() ;
#ifndef	DOS
			if( FlagGamePad )
			{
				MyKey = 0 ;
				KeyVk = 0 ;
			}
#endif
			/*
			 * FIXED: LBA.EXE leaves the pause with the P that ends it
			 * still down, which the next frame takes for a pause
			 * again. This waits for P's release, the game held.
			 */
#ifdef	FIXES
			while( KeyInput( K_P, I_PAUSE ) ) idle() ;
#endif
			if( !FlagMCGA )
			{
				CopyBlock( 5,446,100,479, Screen, 5,446, Log ) ;
				CopyBlockPhys( 5,446,100,479 ) ;
			}
			RestoreTimer() ;
			WaveContinue() ;
		}

		if( MyInput( K_F5, I_ZOOM ) )		// zoom on/off
		{
			/* FEATURE: KeyHeld, with GamePad the Classic's Key. Taken from the Classic 3.2.3. */
			if( FlagMCGA ^= 1 )
			{
				ExtInitMcga() ;
				while( KeyHeld() ) idle() ;
			}
			else
			{
				ExtInitSvga() ;
				FirstTime = TRUE ;
				while( KeyHeld() ) idle() ;
			}
		}
/*
		if( MyKey == K_B )
		{
			if( Wave_Driver_Enable )
			{
				if( (SamplesEnable ^= 1) == 0 )
				{
					HQ_StopSample() ;
					Message( "Samples OFF", TRUE ) ;
				}
				else
				{
					Message( "Samples ON", TRUE ) ;
				}
			}
		}
*/
	} // if !flagfade

/*-------------------------------------------------------------------------*/
/* gere l'ambiance */

		/* vitesse de chute propor pour tous les objets */
		StepFalling = GetRealValue( &RealFalling ) ;
		if( StepFalling == 0 )	StepFalling = 1 ;
		InitRealValue( 0, -256, 5, &RealFalling ) ;

		CameraZone = FALSE ;

		GereAmbiance() ;

/*-------------------------------------------------------------------------*/
/* gere les objets */

		// asm
		ptrobj = ListObjet ;
		for( i=0; i<NbObjets; i++, ptrobj++ )
		{
			ptrobj->HitBy = -1 ;
		}

		GereExtras() ;

		ptrobj = ListObjet ;
		for( i=0; i<NbObjets; i++, ptrobj++ )
		{
			if( ptrobj->WorkFlags & OBJ_DEAD )	continue ;

			// test mort d'un objet

			if( ptrobj->LifePoint == 0 )
			{
				if( i == NUM_PERSO )	// twinsen
				{
					InitAnim( GEN_ANIM_MORT, ANIM_SET, GEN_ANIM_RIEN, NUM_PERSO ) ;
					ptrobj->Move = NO_MOVE ;
				}
				else	// tout objet
				{
					// sample specifique mort ?
					HQ_3D_MixSample( 37, 0x1000+Rnd(2000)-(2000/2), 1,
						ptrobj->PosObjX, ptrobj->PosObjY, ptrobj->PosObjZ ) ;

					// 'explosion' de l'objet
/*					InitSpecial(	ptrobj->PosObjX,
							ptrobj->PosObjY+1000,
							ptrobj->PosObjZ,
							2 ) ;
*/
					if( i == NumPingouin )
					{
						ExtraExplo( ptrobj->PosObjX, ptrobj->PosObjY, ptrobj->PosObjZ ) ;
					}
				}

				if( (ptrobj->OptionFlags & EXTRA_MASK)
				AND !(ptrobj->OptionFlags & EXTRA_GIVE_NOTHING) )
				{
					GiveExtraBonus( ptrobj ) ;
				}
			}

			DoDir( i ) ;

			ptrobj->OldPosX = ptrobj->PosObjX ;
			ptrobj->OldPosY = ptrobj->PosObjY ;
			ptrobj->OldPosZ = ptrobj->PosObjZ ;

			if( ptrobj->OffsetTrack != -1 )
			{
				DoTrack( i ) ;
			}
			DoAnim( i ) ;

			if( ptrobj->Flags & CHECK_ZONE )
			{
				CheckZoneSce( ptrobj, i ) ;
			}

			if( ptrobj->OffsetLife != -1 )
			{
				DoLife( i ) ;
			}

			if( FlagTheEnd != -1 )	return FlagTheEnd ; // mmm violent

			// test des codes jeu ici ?

			if( ptrobj->Flags & CHECK_CODE_JEU )
			{
				ptrobj->CodeJeu = WorldCodeBrick(ptrobj->PosObjX,
								 ptrobj->PosObjY-1,
								 ptrobj->PosObjZ ) ;

				if( (ptrobj->CodeJeu & 0xF0) == 0xF0 )
				{
				switch( ptrobj->CodeJeu & 0x0F )
				{
					case 1: // eau
					if( i == NUM_PERSO )
					{
						if( (Comportement == C_PROTOPACK)
						AND (ptrobj->GenAnim == GEN_ANIM_MARCHE) )
							break ;

						if( !FlagWater )
						{
							InitAnim( GEN_ANIM_NOYADE, ANIM_SET, GEN_ANIM_RIEN, NUM_PERSO ) ;

							ProjettePoint( ptrobj->PosObjX, ptrobj->PosObjY, ptrobj->PosObjZ ) ;
							FlagWater = Yp ;

							// init clipping Y noyade
						}

						ProjettePoint(	ptrobj->PosObjX-WorldXCube,
								ptrobj->PosObjY-WorldYCube,
								ptrobj->PosObjZ-WorldZCube ) ;
						FlagWater = Yp ;

						ptrobj->Move = NO_MOVE ;
						ptrobj->LifePoint = -1 ;
						ptrobj->Flags |= NO_SHADOW ;
					}
					else	// tout objet meurt dans l'eau
					{
						HQ_3D_MixSample( 37, 0x1000+Rnd(2000)-(2000/2), 1,
							ptrobj->PosObjX, ptrobj->PosObjY, ptrobj->PosObjZ ) ;
						// 'explosion' de l'objet

						if( (ptrobj->OptionFlags & EXTRA_MASK)
						AND !(ptrobj->OptionFlags & EXTRA_GIVE_NOTHING) )
						{
							GiveExtraBonus( ptrobj ) ;
						}
						ptrobj->LifePoint = 0 ;
					}
					break ;
				}
				}
			}


			// si aprés la vie on à toujours 0 point de vie
			// destruction definitive
			if( ptrobj->LifePoint <= 0 )
			{
				if( i == NUM_PERSO )
				{
				if( ptrobj->WorkFlags & ANIM_END )
				{
				    if( NbFourLeafClover > 0 )
				    {
					FlagWater = FALSE ;

					// restart
					NbFourLeafClover-- ;

					ListObjet[NUM_PERSO].PosObjX = SceneStartX ;
					ListObjet[NUM_PERSO].PosObjY = SceneStartY ;
					ListObjet[NUM_PERSO].PosObjZ = SceneStartZ ;

					NewCube = NumCube ;
					FlagChgCube = 3 ;

					ListObjet[NUM_PERSO].LifePoint = 50 ;
					MagicPoint = MagicLevel * 20 ;

					StartXCube = ((ListObjet[NUM_PERSO].PosObjX+DEMI_BRICK_XZ)/SIZE_BRICK_XZ) ;
					StartYCube = ((ListObjet[NUM_PERSO].PosObjY+SIZE_BRICK_Y)/SIZE_BRICK_Y) ;
					StartZCube = ((ListObjet[NUM_PERSO].PosObjZ+DEMI_BRICK_XZ)/SIZE_BRICK_XZ) ;

					FirstTime = TRUE ;
					FlagFade = TRUE ;
					goto startloop ;
				    }
				    else	// game over
				    {

					NbFourLeafClover = NbCloverBox / 2 ;
					ListObjet[NUM_PERSO].LifePoint = 25 ;
					MagicPoint = (MagicLevel*20) / 2 ;
					Comportement = SaveComportement ;
					ListObjet[NUM_PERSO].Beta = SaveBeta ;

					if( GameOverCube != NumCube )
					{
						NumCube = GameOverCube ;
						SceneStartX = SceneStartY = SceneStartZ = -1 ; // mean use startpos
					}
#ifdef	DOS
					SaveGame() ;
#else
					/* FEATURE: with SaveAnywhere the last save and current.lba stay. Taken from LBA2. */
					if( !FlagSaveAnywhere )	SaveGame() ;
#endif

					GameOver() ;

#ifndef	DOS
					if( FlagSaveAnywhere )	return 2 ;	// GameOver, comme dans LBA2
#endif
					return 0 ;
				    }
				}
				}
				else	// autre obj
				{
#ifdef	FIXES
					// ses boucles, s'il meurt ici (LM_SUICIDE et
					// LM_KILL_OBJ l'ont déjà marqué OBJ_DEAD)
					if( !(ptrobj->WorkFlags & OBJ_DEAD) )
					{
						HQ_StopSamplesObj( i, -1 ) ;
					}
#endif
					CheckCarrier( i ) ;
					ptrobj->WorkFlags |= OBJ_DEAD ;
					ptrobj->Body = -1 ;
					ptrobj->ZoneSce = -1 ;
				}
			}

			if( NewCube != -1 )
			{
				goto startloop ;
			}
		}

/*
ptrobj = &ListObjet[ 4 ] ;
CoulText( 15, 0 ) ;

Text( 10,10, "%F       GenAnim: %d ", ptrobj->GenAnim ) ;
Text( 10,20, "%F          Anim: %d ", ptrobj->Anim ) ;
Text( 10,30, "%F         Frame: %d ", ptrobj->Frame ) ;
Text( 10,40, "%F       GenBody: %d ", ptrobj->GenBody ) ;
Text( 10,50, "%F          Body: %d ", ptrobj->Body ) ;
Text( 10,60, "%F    LabelTrack: %d ", ptrobj->LabelTrack ) ;
Text( 10,70, "%FMemoLabelTrack: %d ", ptrobj->MemoLabelTrack ) ;
*/

// Text( 0,110, "%FListFlagGame[134] = %d",ListFlagGame[134] ) ;


/*-------------------------------------------------------------------------*/
/* recentre sur hero (numobjfollow) */

	if( !CameraZone )
	{
		T_OBJET	*ptrobj ;

		ptrobj = &ListObjet[ NumObjFollow ] ;

		ProjettePoint(	ptrobj->PosObjX-StartXCube*SIZE_BRICK_XZ,
				ptrobj->PosObjY-StartYCube*SIZE_BRICK_Y,
				ptrobj->PosObjZ-StartZCube*SIZE_BRICK_XZ ) ;

		/*
		 * FEATURE: the camera follows Twinsen within the same margins
		 * from the edges of a screen of any size. The port's own.
		 */
		if( Xp<80 OR Xp>LARGEUR_ECRAN-101 OR Yp<80 OR Yp>HAUTEUR_ECRAN-51 )
		{
			xm = (ptrobj->PosObjX+DEMI_BRICK_XZ)/SIZE_BRICK_XZ ;
			ym =  ptrobj->PosObjY/SIZE_BRICK_Y ;
			zm = (ptrobj->PosObjZ+DEMI_BRICK_XZ)/SIZE_BRICK_XZ ;

			StartXCube = xm + ((xm-StartXCube))/2;
			StartYCube = ym ;
			StartZCube = zm + ((zm-StartZCube))/2;

			if( StartXCube >= SIZE_CUBE_X )	StartXCube = SIZE_CUBE_X - 1 ;
			if( StartZCube >= SIZE_CUBE_Z )	StartZCube = SIZE_CUBE_Z - 1 ;

			FirstTime = TRUE ;
		}
	}

/*-------------------------------------------------------------------------*/
/* affiche tout */

#ifndef	DOS
		FlagMainAff = TRUE ;	// les sauvegardes d'une nouvelle scène
#endif
		AffScene( FirstTime ) ;
#ifndef	DOS
		FlagMainAff = FALSE ;
#endif

		FirstTime = FALSE ;

		CmptFrame++ ;

#ifdef	DEBUG_TOOLS
		if( NbFramePerSecond < MinNbf )	MinNbf = NbFramePerSecond ;
		if( NbFramePerSecond > MaxNbf )	MaxNbf = NbFramePerSecond ;

		TotalNbf += NbFramePerSecond ;
		NbNbf++ ;
#endif
	}

	return 0 ;
}

/*══════════════════════════════════════════════════════════════════════════*
			    █▄ ▄█ █▀▀▀█  █    ██▄ █
			    ██▀ █ ██▀▀█  ██   ██▀██
			    ▀▀  ▀ ▀▀  ▀  ▀▀   ▀▀  ▀
 *══════════════════════════════════════════════════════════════════════════*/
/*──────────────────────────────────────────────────────────────────────────*/

void	ReadVolumeSettings()
{
	ULONG	i ;
	LONG	BSample, BMusic, BCD, BLine, BMaster ;

//	Test which settings are available

	BSample	= BMusic = BCD = BLine = BMaster = 0 ;

	MixerGetInfo(	&BSample,
			&BMusic,
			&BCD,
			&BLine,
			&BMaster ) ;

	MixMusic = BMusic ;

	//	Build the menu


	GameVolumeMenu[4+2] = 1  ;
	GameVolumeMenu[4+3] = 10 ;

	i = 2 ;
	if (BSample)
	{
		GameVolumeMenu[4+i*2]	= 2  ;
		GameVolumeMenu[4+i*2+1]	= 11 ;
		i++;
	}
	if (BCD)
	{
		GameVolumeMenu[4+i*2]	= 3  ;
		GameVolumeMenu[4+i*2+1]	= 12 ;
		i++;
	}
	if (BLine)
	{
		GameVolumeMenu[4+i*2]	= 4  ;
		GameVolumeMenu[4+i*2+1]	= 13 ;
		i++;
	}
#ifndef	DOS
	/*
	 * FEATURE: the voices' volume before the master's while the voices
	 * play, their samples the wave driver's, but in the disk version,
	 * whose voices stay off, then after the entries the entry Escape
	 * picks, the first. Taken from the Classic 3.2.3.
	 */
	if (Wave_Driver_Enable AND !FlagDiskVersion)
	{
		GameVolumeMenu[4+i*2]	= 11 ;
		GameVolumeMenu[4+i*2+1]	= 0x1004 ;
		i++;
	}
#endif
	if (BMaster)
	{
		GameVolumeMenu[4+i*2]	= 5  ;
		GameVolumeMenu[4+i*2+1]	= 14 ;
		i++;
	}
	GameVolumeMenu[4+i*2]	= 0  ;
	GameVolumeMenu[4+i*2+1]	= 16 ;

	GameVolumeMenu[1] = i+1;
#ifndef	DOS
	GameVolumeMenu[4+(i+1)*2] = 0 ;	// FEATURE: Escape's entry after the entries built, the first. Taken from the Classic 3.2.3.
#endif

//	Read mixer settings

	MixerGetVolume(	&SampleVolume,
			&MusicVolume,
			&CDVolume,
			&LineVolume,
			&MasterVolume ) ;

//	Read config file

	Def_ReadValue2( PathConfigFile, "WaveVolume", &SampleVolume ) ;
	Def_ReadValue2( PathConfigFile, "MusicVolume", &MusicVolume ) ;
	Def_ReadValue2( PathConfigFile, "CDVolume", &CDVolume ) ;
	Def_ReadValue2( PathConfigFile, "LineVolume", &LineVolume ) ;
	Def_ReadValue2( PathConfigFile, "MasterVolume", &MasterVolume ) ;
#ifndef	DOS
	/*
	 * FEATURE: the voices' volume, 255 while the file leaves it out,
	 * kept within 0 to 255. Taken from the Classic 3.2.3.
	 */
	Def_ReadValue2( PathConfigFile, "VoiceVolume", &VoiceVolume ) ;
	if( VoiceVolume < 0 )	VoiceVolume = 0 ;
	if( VoiceVolume > 255 )	VoiceVolume = 255 ;
#endif


//	Reset the mixer to correct values

	if (!MixMusic)
	{
		MaxVolume = MusicVolume ;
		VolumeMidi( 100 ) ;
	}

	MixerChangeVolume(	SampleVolume,
				MusicVolume,
				CDVolume,
				LineVolume,
				MasterVolume ) ;
}

/*──────────────────────────────────────────────────────────────────────────*/

void	WriteVolumeSettings()
{
	Def_WriteValue( PathConfigFile, "WaveVolume", SampleVolume ) ;
	Def_WriteValue( PathConfigFile, "MusicVolume", MusicVolume ) ;
	Def_WriteValue( PathConfigFile, "CDVolume", CDVolume ) ;
	Def_WriteValue( PathConfigFile, "LineVolume", LineVolume ) ;
	Def_WriteValue( PathConfigFile, "MasterVolume", MasterVolume ) ;
#ifndef	DOS
	Def_WriteValue( PathConfigFile, "VoiceVolume", VoiceVolume ) ;	// FEATURE: the voices' volume. Taken from the Classic 3.2.3.
#endif
}

/*──────────────────────────────────────────────────────────────────────────*/

void	InitProgram()
{
	InitAdelineSystem( "LBA.CFG",	INIT_SVGA +
					INIT_WAVE +
					INIT_MIXER +
					INIT_MIDI ) ;

#ifdef	TRACE
	AsciiMode = TRUE 	;
#endif

#ifdef	CDROM
#ifndef	DOS
	/* FEATURE: the disk version shows its dialogues as text alone. Taken from the floppy release. */
	if( !FlagDiskVersion )
#endif
	InitVoiceFile()	;
#endif
#ifndef	DOS

//	sauvegarde de la scène en cours: SaveAnywhere ON

	if( gamekey( PathConfigFile, "SaveAnywhere" ) )
	{
		FlagSaveAnywhere = TRUE ;

		/*
		 * FEATURE: LBA2 manages its saves in their list alone, and
		 * Saved games management leaves the option menu. Taken from
		 * LBA2.
		 */
		DelMenuEntry( GameOptionMenu, 46 ) ;	// gestion saved game
	}

	/*
	 * FEATURE: lba.cfg's SkipLogo, ON for a key that passes the logo at
	 * the start, as the Classic always lets it, OFF for the logo whole.
	 * Taken from the Classic 3.2.3.
	 */
	FlagSkipLogo = gamekey( PathConfigFile, "SkipLogo" ) ;

	/*
	 * FEATURE: Widescreen display leaves the option menu where the
	 * display is 4:3 or narrower, which gives the screen 640x480 at
	 * either choice. The port's own.
	 */
	if( Wide_X == 640 )
	{
		DelMenuEntry( GameOptionMenu, 0x2001 ) ;	// affichage écran large
	}

	/*
	 * FEATURE: Controls leaves the option menu with GamePad OFF, its
	 * pages those of the Classic's input. The port's own. So does the
	 * quit menu's Option menu, the Classic's.
	 */
	if( !FlagGamePad )
	{
		DelMenuEntry( GameOptionMenu, 0x1005 ) ;	// controls
		DelMenuEntry( GameQuitMenu, 23 ) ;	// menu des options
	}
#endif
}

#ifndef	DOS
/*══════════════════════════════════════════════════════════════════════════*/
/*
 * FEATURE: the four advanced options kept from a run to the next, in
 * lba.cfg's CombatAuto, Shadow, SceZoom and FillDetails, LbaWin 0.8.0's.
 * LoadAdvancedSettings is TLBA1C.exe 0x421dc0 and SaveAdvancedSettings
 * 0x421e80. Taken from the Classic 3.2.3.
 *
 * FIXED: TLBA1C.exe writes them as it ends alone (ClearAll, 0x421ee0),
 * so that a run ended while the credits play, which show no shadows,
 * keeps none. AdvancedOptions writes them as they change.
 */

void	LoadAdvancedSettings()
{
	CombatAuto = (WORD)gamekey( PathConfigFile, "CombatAuto" ) ;
	Shadow = (WORD)gamekey( PathConfigFile, "Shadow" ) ;
	SceZoom = (WORD)gamekey( PathConfigFile, "SceZoom" ) ;
	SetFillDetails( gamekey( PathConfigFile, "FillDetails" ) ) ;
}

void	SaveAdvancedSettings()
{
	Def_WriteValue( PathConfigFile, "CombatAuto", CombatAuto ) ;
	Def_WriteValue( PathConfigFile, "Shadow", Shadow ) ;
	Def_WriteValue( PathConfigFile, "SceZoom", SceZoom ) ;
	Def_WriteValue( PathConfigFile, "FillDetails", FillDetails ) ;
}
#endif

/*══════════════════════════════════════════════════════════════════════════*/

void	TheEnd( WORD num, UBYTE *error )
{
#ifdef	DEBUG_TOOLS
	MemoMinDosMemory = (ULONG)DosMalloc( -1, NULL ) ;// Dos memory after inits
#endif

#ifndef	DOS
	/*
	 * FEATURE: what ends the game is told in a box too, as a program
	 * started from a desktop has no console. The port's own.
	 */
	if( *error )
	{
		alert( FALSE, num == ERROR_FILE_NOT_FOUND ? "File not found: %s" :
			num == NOT_ENOUGH_MEM ? "Not Enough Memory: %s" : "%s", error ) ;
	}
#endif

#ifdef	CDROM
#ifndef	DOS
	/* FEATURE: the disk version leaves the voices and the CD aside. Taken from the floppy release. */
	if( !FlagDiskVersion )
	{
#endif
	ClearVoiceFile()	;
	ClearCDR() ;
#ifndef	DOS
	}
#endif
#endif
	ClearAdelineSystem() ;

	printf( Version ) ;	/*	dans version.c	*/

#ifdef	DEBUG_TOOLS
	printf( "* Start Extended Memory was %ld\n", MemoMemory ) ;
	printf( "* Start Dos Memory was %ld\n", MemoDosMemory ) ;
	printf( "* Min Dos Memory was %ld\n", MemoMinDosMemory ) ;
	printf( "* HQR Sprite: %ld\n", SpriteMem ) ;
	printf( "      Sample: %ld\n", SampleMem ) ;
	printf( "        Anim: %ld\n", AnimMem ) ;

	printf( "* Size HQM Memory was %ld\n", Size_HQM_Memory ) ;
	printf( "* Max Used HQM memory was %ld\n", UsedHQMemory ) ;
#endif
	switch( num )
	{
		case ERROR_FILE_NOT_FOUND:
			printf( "File not found: %s\n", error ) ;
			break ;

		case NAME_NOT_FOUND:
			printf( "Critical error: ident name not found: %s\n", error ) ;
			break ;

		case NOT_ENOUGH_MEM:
			printf( "Not Enough Memory: %s (SEE README.TXT)\n", error ) ;
			break ;

		case PROGRAM_OK:
#ifdef	DEBUG_TOOLS
			if( NbNbf )
			{
				printf( "* Frame speed status:\n" ) ;
//				printf( "  Minimal frame rate occured: %d\n", MinNbf ) ;
				printf( "  Maximal frame rate occured: %d\n", MaxNbf ) ;
//				printf( "  number of frame is %f\n", NbNbf ) ;
//				printf( "  (total of frame's NbFramePerSecon is %f )\n", TotalNbf ) ;
				printf( "  Average frame rate was %d\n", TotalNbf/NbNbf ) ;
				printf( "%s\n", error ) ;
			}
#endif
			printf( "%s\n", error )	;
			printf( "\nOK.\n" ) ;
			break ;
	}
	RestoreDiskEnv() ;
	exit( 0 ) ;
}

/*══════════════════════════════════════════════════════════════════════════*/

#ifdef	DOS
int	__far	Critical_Error_Handler( unsigned deverr,
					unsigned errcode,
					unsigned far *devhdr )
{
	return( _HARDERR_RETRY )	;
}

/*══════════════════════════════════════════════════════════════════════════*/
#endif

#ifdef	DEBUG_TOOLS
void	Message( UBYTE *mess, WORD flag )
{
	WORD	x ;

	CoulText( 15, 0 ) ;
	PalOne( 15, 255, 255, 255 ) ;
	x = (strlen(mess)*8)/2 ;
	MemoClip() ;

	Text( 320-x,236, "%s", mess ) ;
	Rect( 320-x-4, 234, 320+x+4, 248, 15 ) ;
	CopyBlockPhys( 320-x-4, 234, 320+x+4, 248 ) ;

	if( flag )
	{
		while( Key OR Joy OR Fire ) idle() ;
		while( !Key AND !Joy AND !Fire ) idle() ;
	}
	RestoreClip() ;
}
#else
void	Message(  UBYTE *mess, WORD flag )
{
}
#endif

/*══════════════════════════════════════════════════════════════════════════*/
/*══════════════════════════════════════════════════════════════════════════*/

int	main( int argc, char *argv[] )
{
	WORD	n ;
	ULONG	memory ;
	ULONG	memotimer ;

#ifdef	DOS
	_harderr_( Critical_Error_Handler )	;

#endif
#ifdef	DEBUG_TOOLS
	MemoMemory = (ULONG)Malloc( -1 ) ;	// memory at start
	MemoDosMemory = (ULONG)DosMalloc( -1, NULL ) ;// Dos memory at start
#endif

	GetDiskEnv( argv[0] ) ;		/* org path program path... */

#ifndef	DOS
	/*
	 * FEATURE: a game's directory holding the floppy release's stills,
	 * FLA_GIF.HQR, plays as the disk version, its source built with CDROM
	 * undefined: the dialogues in text, the music from the XMIDI and the
	 * movies as stills, the CD left aside. Taken from the floppy release.
	 */
	if( FileSize( "FLA_GIF.HQR" ) )
	{
		FlagDiskVersion = TRUE ;
		FlaFromCD = FALSE ;
	}
#endif

	InitProgram() ;			/* init graphmode timer ... */

#ifndef	DOS
	/*
	 * FEATURE: GamePad: the Classic's bindings read from lba.cfg, as its
	 * lba_main (TLBA1C.exe 0x422170) reads them after its InitProgram.
	 * Taken from the Classic 3.2.3.
	 */
	if( FlagGamePad )	InitInput() ;
#endif

// infos from lba.cfg

	ReadVolumeSettings() ;

#ifndef	DOS
	LoadAdvancedSettings() ;	// FEATURE: the advanced options lba.cfg keeps. Taken from the Classic 3.2.3.
#endif

	/*
	 * FIXED: LBA.EXE takes Def_ReadValue's -1, which a missing setup.lst
	 * or Version_US gives, for the North American version, its
	 * Relentless bumpers and its credits' first line. Version_US starts
	 * FALSE and the key alone sets it. Taken from LbaWin 0.8.1.
	 */
#ifdef	FIXES
	Def_ReadValue2( "setup.lst", "Version_US", &Version_US ) ;
#else
	Version_US = Def_ReadValue( "setup.lst", "Version_US" ) ;
#endif

	InitLanguage() ;	// multilangue

// déclarations HQR ressource

#ifndef	DOS
	/*
	 * FEATURE: with MusicJingles: Classic the tunes play from their
	 * files, and the start passes over the XMIDI's bank, as the Classic's
	 * lba_main (TLBA1C.exe 0x422170) does, so that a game's directory
	 * holding the tunes' files in the bank's place, as the Classic's
	 * Common does, keeps its tunes. Taken from the Classic 3.2.3.
	 */
	if( MusicJingles != JINGLES_CLASSIC )
#endif
	if( Midi_Driver_Enable )
	{
		if( MidiFM )
		{
			HQR_Midi =	HQR_Init_Ressource(
					PATH_RESSOURCE"midi_sb.hqr",
// ATTENTION size du plus gros xmi
					32000,
					2 ) ;
		}
		else
		{
			HQR_Midi =	HQR_Init_Ressource(
					PATH_RESSOURCE"midi_mi.hqr",
// ATTENTION size du plus gros xmi
					32000,
					2 ) ;
		}

		if( !HQR_Midi )
		{
			Message( "HQR_Midi not enough memory", TRUE ) ;
			Midi_Driver_Enable = FALSE ;
		}

//		InitPathMidiSampleFile( PATH_RESSOURCE ) ;
	}

// presentation

	Screen = Malloc( LARGEUR_MAX*HAUTEUR_ECRAN + 500 ) ;	// + decomp marge
	if( !Screen )	TheEnd( NOT_ENOUGH_MEM, "Screen" ) ;

#ifndef	DEBUG_TOOLS

// logo adeline
#ifdef	DOS
	AdelineLogo() ;

// pause logo
	memotimer = TimerRef ;
	while( TimerRef < (memotimer+50*4) ) idle() ;
#else
	/*
	 * FEATURE: with SkipLogo the logo's pause waits after the loading,
	 * counted from the logo's end, and a logo that a key cut passes it,
	 * as lba_main (TLBA1C.exe 0x42227e) keeps the logo's end. Taken
	 * from the Classic 3.2.3.
	 */
	memotimer = 0 ;
	if( !AdelineLogo() )	memotimer = TimerRef ;

// pause logo
	if( !FlagSkipLogo )
		while( TimerRef < (memotimer+50*4) ) idle() ;
#endif
#endif

// check cd rom

#ifdef	DEMO
	FlaFromCD = TRUE ;		// fla sur HD
	strcpy( PathFla, "" ) ;		// version demo fla in current dir
#else

#ifdef	CDROM
#ifndef	DOS
	/*
	 * FEATURE: the disk version leaves the CD aside, its movies' path
	 * the hard disk's. Taken from the floppy release.
	 */
	if( FlagDiskVersion )
	{
		strcpy( PathFla, "FLA\\" ) ;
	}
	else
#endif
	if( InitCDR( "CD_LBA" ) )
	{
		/*
		 * FIXED: LBA.EXE writes the CD's drive letter into a string
		 * literal, which gcc and mingw make read-only. This array holds
		 * the same bytes.
		 */
#ifdef	FIXES
		static	UBYTE	drive[] = "D:" ;
#else
		UBYTE	*drive = "D:" ;
#endif

		// cherche un fichier pour version preview

		drive[0] = 'A' + DriveCDR ;
		strcpy( PathFla, drive ) ;
		strcat( PathFla, "\\LBA\\FLA\\" ) ;
	}
#ifndef	DOS
	/*
	 * FEATURE: without the CD, the movies play from FLA\ where the
	 * preferences or a game's directory hold their samples, FLASAMP.HQR,
	 * as the source's build for the hard disk reads them, and the CD's
	 * other files where its directory holds them: the Classic's Common
	 * and LbaWin's install, its movies copied there, hold the CD's
	 * movies and voices. The port's own.
	 */
	else if( FileSize( "FLA\\FLASAMP.HQR" ) )
	{
		strcpy( PathFla, "FLA\\" ) ;
	}
	/*
	 * FEATURE: DotEmu's trees keep the movies' samples apart from the
	 * movies, the Enhanced Edition's in HQR\, Android's beside its other
	 * files: the samples at a game directory's root start the game too,
	 * the movies sought in FLA\ and by their name alone. The port's own.
	 */
	else if( FileSize( "FLASAMP.HQR" ) )
	{
		strcpy( PathFla, "FLA\\" ) ;
	}
#endif
	else	TheEnd(PROGRAM_OK, "No CD")	;

#ifdef	DOS
	/*
	 * DOS's drives: the port's CD is a directory or an image, its D: a
	 * name of its own.
	 */
	if ( ProgDrive[0]-'A' == DriveCDR )// A=0 , B=1 etc.
		TheEnd(PROGRAM_OK, "Type INSTALL")	;
#endif

#else
	strcpy( PathFla, "FLA\\" ) ;	// version cdrom sur hd (fla only)
#endif

#endif

// divers malloc

	BufSpeak = DosMalloc( 256*1024 + 34, NULL ) ;
	if( !BufSpeak )	TheEnd( NOT_ENOUGH_MEM, "BufSpeak (Dos Memory)" ) ;

#ifdef	CDROM
	BufMemoSeek = SmartMalloc( 2048L ) ;
	if( !BufMemoSeek )	TheEnd( NOT_ENOUGH_MEM, "BufMemoSeek" ) ;
#endif
	BufText = SmartMalloc( 25000L ) ;
	if( !BufText )	TheEnd( NOT_ENOUGH_MEM, "BufText" ) ;

	BufOrder = SmartMalloc( 1024L ) ;
	if( !BufOrder )	TheEnd( NOT_ENOUGH_MEM, "BufOrder" ) ;


	PtrBufferAnim = BufferAnim = SmartMalloc( 5000L ) ;
	if( !BufferAnim ) TheEnd( NOT_ENOUGH_MEM, "Buffer Anim" ) ;

	InitBufferCube() ;

	InventoryObj = HQR_Init_Ressource( PATH_RESSOURCE"invobj.hqr", 20000, 30 ) ;
	if( !InventoryObj )	TheEnd( NOT_ENOUGH_MEM, "HQR Inventory" ) ;

	if( !HQM_Init_Memory( 400000 ) )
	{
		TheEnd( NOT_ENOUGH_MEM, "HQMemory" ) ;
	}

// load ressources diverses

	PtrPal = LoadMalloc_HQR( PATH_RESSOURCE"ress.hqr", RESS_PAL ) ;
	BufferShadow = LoadMalloc_HQR( PATH_RESSOURCE"ress.hqr", RESS_SHADOW_GPH ) ;
	PtrZvExtra = LoadMalloc_HQR( PATH_RESSOURCE"ress.hqr", RESS_GOODIES_GPC ) ;
	LbaFont = LoadMalloc_HQR( PATH_RESSOURCE"ress.hqr", RESS_FONT_GPM ) ;
	if( !LbaFont )	TheEnd( NOT_ENOUGH_MEM, "LbaFont" ) ;

	SetFont( LbaFont, 2, 8 )	;
	CoulFont( 14 )			;
	CoulDial( 136, 143, 2 )		;

#ifndef	DOS
	/*
	 * FEATURE: with GamePad the behaviours' names read, as the Classic's
	 * lba_main reads them once its font is set (TLBA1C.exe 0x4223d8).
	 * Taken from the Classic 3.2.3.
	 */
	if( FlagGamePad )	InitComportementNames() ;
#endif

// buffers variables en fonctions de la mémoire dispo

//	Message( Itoa( Malloc(-1) ), TRUE ) ;

	memory = (ULONG)Malloc( -1 ) ;

	SpriteMem = (memory/8) ;
	SampleMem = (memory/8)*4 ;
	AnimMem   = (memory/8)*2 ;

	if( SpriteMem < 50000 )	 	SpriteMem = 50000 ;
	if( SampleMem < 200000 ) 	SampleMem = 200000 ;
	if( AnimMem   < 100000 )	AnimMem   = 100000 ;

	if( SpriteMem > 400000 )	SpriteMem = 400000 ;
	if( SampleMem > 4500000 ) 	SampleMem = 4500000 ;
	if( AnimMem   > 300000 )	AnimMem   = 300000 ;

// buffer sprites

	HQRPtrSpriteExtra =	HQR_Init_Ressource(
				PATH_RESSOURCE"sprites.hqr",
				SpriteMem,
				SpriteMem/1000 ) ;

	if( !HQRPtrSpriteExtra ) TheEnd( NOT_ENOUGH_MEM, "HQRPtrSpriteExtra" ) ;

// buffer samples

	if( Wave_Driver_Enable )
	{
		// déclare ressource samples buffer
		HQR_Samples = HQR_Init_Ressource(
				PATH_RESSOURCE"samples.hqr",
				SampleMem,
				SampleMem/5000 ) ;

		SamplesEnable = TRUE ;

		if( !HQR_Samples )
		{
			Message( "HQR_Samples not enough memory", TRUE ) ;
			Wave_Driver_Enable = FALSE ;
			SamplesEnable = FALSE ;
		}
	}

// buffer animations

	HQR_Anims =	HQR_Init_Ressource(
			PATH_RESSOURCE"Anim.hqr",
			AnimMem,
			AnimMem/800 ) ;

	if( !HQR_Anims )
	{
		TheEnd( NOT_ENOUGH_MEM, "HQR_Anims" ) ;
	}


#ifndef	DEBUG_TOOLS
#ifndef	DOS
	/*
	 * FEATURE: with SkipLogo the logo's pause, after the loading, ends
	 * on a key, Fire or Joy, as lba_main (TLBA1C.exe 0x4224aa) waits.
	 * Taken from the Classic 3.2.3.
	 */
	if( FlagSkipLogo AND memotimer )
	{
		memotimer += 50*4 ;
		while( TimerRef < memotimer )
		{
			idle() ;
			if( Key OR Fire OR Joy )	break ;
		}
	}
	/*
	 * FEATURE: with SkipLogo the screen fades from the palette shown,
	 * PalEntries, as lba_main (TLBA1C.exe 0x4224ee) fades it, so that a
	 * logo that a key cut in its white fade fades from its grey. Taken
	 * from the Classic 3.2.3.
	 */
	/*
	 * FIXED: the Classic fades PalEntries itself, which each step's
	 * Palette writes over, so that each step takes its percent of the
	 * step before and the screen is black within a third of the fade.
	 * This fades a copy, made in PalettePcx, which the bumper loads
	 * again.
	 */
	if( FlagSkipLogo )	memmove( PalettePcx, PalEntries, 768 ) ;
#endif
// bumper
	FadeToBlack( PalettePcx ) ;

	if( Version_US )	RessPict( RESS_BUMPER_PCR ) ;
	else			RessPict( RESS_BUMPER2_PCR ) ;

	TimerPause( 4 ) ;
	FadeToBlack( PalettePcx ) ;

// logo EA

	RessPict( RESS_BUMPER_EA_PCR ) ;
	TimerPause( 2 ) ;
	FadeToBlack( PalettePcx ) ;

// FLA intro

	PlayAnimFla( "DRAGON3" ) ;
#endif

// main game menu

//	FadeToBlack( PalettePcx ) ;

	Load_HQR( PATH_RESSOURCE"ress.hqr", Screen, RESS_MENU_PCR ) ;
	windowpicture( Screen ) ;
	CopyScreen( Screen, Log ) ;
	Flip() ;
	FadeToPal( PtrPal ) ;

	MainGameMenu() ;

	TheEnd( PROGRAM_OK, "" ) ;
}

/*══════════════════════════════════════════════════════════════════════════*/






