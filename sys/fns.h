/* A function that never returns, and one whose nth argument is printf's format for those after it, as gcc and clang check them. */
#ifdef __GNUC__
#define NORETURN	__attribute__((noreturn))
#define FORMAT(n)	__attribute__((format(printf, n, n+1)))
#else
#define NORETURN
#define FORMAT(n)
#endif

/* compat.c */
int	watcomstricmp(const char*, const char*);
int	watcomstrnicmp(const char*, const char*, size_t);
char*	watcomstrupr(char*);
char*	watcomitoa(int, char*, int);
void	watcomsplitpath(const char*, char*, char*, char*, char*);
char*	watcomgetcwd(char*, int);
int	watcomchdir(const char*);

/* cdimage.c */
Image*	imageopen(char*, char*, int);
void	imageclose(Image*);
int	imagefile(Image*, char*, uint32_t*, uint32_t*);
int	imagedir(Image*, char*);
uint32_t	imageread(Image*, uint32_t, uint32_t, uint8_t*, uint32_t);
int	imagelist(Image*, char*, void(*)(void*, char*, int, uint32_t, uint16_t, uint16_t), void*);
char*	imagelabel(Image*);
uint32_t	imageaudio(Image*, int32_t);
int	imagecoded(Image*, int32_t);
int32_t	tracknum(const char*);
int	imagesound(Image*, char*, int32_t*, uint32_t*, uint32_t*);
uint32_t	imagetrackread(Image*, int32_t, uint64_t, uint8_t*, uint32_t);
const char*	imagewhere(Image*, uint32_t, uint32_t, uint32_t, uint64_t*, uint64_t*);
const char*	imagetrackwhere(Image*, int32_t, uint64_t*, uint64_t*);

/* decode.c */
Decoder*	decopen(const char*, int);
void	decinfo(Decoder*, uint32_t*, uint32_t*, uint64_t*);
uint64_t	decread(Decoder*, int16_t*, uint64_t);
int	decseek(Decoder*, uint64_t);
void	decclose(Decoder*);

/* files.c */
int	isdir(const char*);
void	setpref(char*);
void	setdirs(char*, char**, int, char**, int);
void	bindcds(char**, int);
int	bindpath(int, char*, char*, char*, int);
int	bindimage(int, char*, char*, char*, char*, int);
int	bindfile(int, char*, char*, char*, int);
int	bindtext(int, char*, const char*, char*, int);
int	setprogdir(const char*);
void	bindconfig(char*, const char*);
int	findhost(const char*, const char*, char*, int);
int	prefready(char*, int);
void	setwriter(void(*)(int));
void	writer(void);
int	stepwrite(void);
int	endwrites(char*, int);
void	warmgame(void);
void	warmfile(const char*, uint64_t, uint64_t);
int32_t	renamefile(char*, char*);
int32_t	freshen(char*);
int	readpath(char*, char*, int);
int	havefile(char*);
int	havecd(void);
int	cdimagefile(char*, Image**, uint32_t*, uint32_t*);
int	cdtrack(char*, Image**, int32_t*, uint32_t*, uint32_t*);
int32_t	OpenRead(char*);
int32_t	OpenWrite(char*);
uint32_t	Read(int32_t, void*, uint32_t);
uint32_t	Write(int32_t, void*, uint32_t);
void	Close(int32_t);
int32_t	Seek(int32_t, int32_t, int32_t);
uint32_t	FileSize(char*);

/* install.c */
char*	startin(char*, const char*, char**, int, const char*);
void	setdrives(int);
#ifndef _WIN32
int	cdmount(char*, char*, int);
#endif

/* mem.c */
void	meminit(void);
void*	Malloc(int32_t);
void*	HostMalloc(int32_t);
uint32_t	memoffset(const void*);
void*	mempointer(uint32_t);
void	Free(void*);
uint32_t	memleft(void*);

/* video.c */
void	videoinit(void);
int32_t	SetFullScreen(int32_t);
int32_t	SetSmoothScaling(int32_t);
void	pushscreen(void);
void	pushwindow(void);
void	poparea(void);
void	windowpicture(void*);
void	writewide(void*);
void	WriteFullScreen(void);
void	PalMulti(int16_t, int16_t, uint8_t*);

/* shot.c */
void	TakeScreenShot(void);

/* modes.c */
int	readmode(char*, char*, char**);
int	readswitch(char*, char*, int);
int32_t	automode(char*);
int32_t	musicmode(char*, char*);
void	readplatform(char*, int*);
int32_t	gamekey(char*, char*);
char*	gamekeyname(int);

/* sdl.c */
NORETURN FORMAT(1) void	fatal(char*, ...);
FORMAT(2) int	alert(int, char*, ...);
NORETURN void	portexit(int);
uint64_t	sdlnanos(void);
void	sdlsleep(uint64_t);
void	sdlshow(void);
void	dacrgb(uint32_t*);
void	sdldesktop(int*, int*);
void	sdldisplay(void);
void	setdisplay(int, int);
uint64_t	sdlwindowframe(void);
uint64_t	sdlrefresh(void);
void	setrefresh(uint64_t);
void	sdlvsync(int);
void	sdlscreen(void);
void	sdlfilter(int);
void	sdlsize(void);
void	sdlclose(void);
void	sdlfullscreen(int);
void	sdlgamepad(void);
void	sdlpadclear(void);
void	sdlpoll(void);
void	sdlwave(const uint32_t*, int, int);
void	sdlwavegain(float);
void	sdlcd(const void*, int);
void	sdlcdstop(void);
void	sdlcdgain(float);
void	sdlpstrack(const void*, int);
void	sdlpstrackstop(void);
void	sdlvoice(int, void*, int, int, int);
void	sdlvoicestop(int);
void	sdlvoicegain(int, float);
void	sdlmidi(int16_t*, int, int);
void	sdlmidigain(float);
void	sdllate(void);

/* wide.c */
int32_t	screenwidth(int, int);

/* timer.c */
void	clockinit(void);
void	endrun(void);
void	holdterm(int);
void	pump(void);
void	idle(void);
uint64_t	pumps(void);
uint64_t	clocklag(void);
uint64_t	clocklate(void);
void	clockagain(void);
uint32_t	shown(void);
void	vsync(void);
void	framesync(void);
uint32_t	timegettime(void);
uint64_t	framepace(uint64_t, uint64_t);
int	vsyncframes(uint64_t, uint64_t);
void	displayvsync(void);
int32_t	SetDisplaySync(int32_t);

/* cd.c */
void	cdtick(uint64_t);
void	pstrackstop(void);
int	pstrackplaying(void);
void	pstrackvolume(int32_t);
void	pstrackfade(uint32_t);
void	pstrackpause(void);
void	pstrackresume(void);
int32_t	cutlength(int32_t);
void	cutplay(int32_t);

/* replay.c */
void	recordinput(char*);
void	recorddisplay(int, int);
void	playinput(char*);
int	playing(void);
void	keyin(int, int);
void	wordin(int);
void	padin(int, int);
void	vkin(int, int);
void	replay(uint64_t);
void	sumto(char*);
uint32_t	crc(uint32_t, const uint8_t*, size_t);
void	shotat(uint32_t, uint32_t, uint32_t);
void	summed(uint32_t, uint64_t);
void	summedwave(uint64_t, const uint32_t*, int, const uint8_t*, int);
void	summedcd(uint64_t, const uint8_t*, int);
void	summedpstrack(uint64_t, uint8_t*, int);
void	summedmidi(uint64_t, int16_t*, int);
void	summedstream(uint64_t, uint8_t*, int);
void	waveto(char*);
void	musicto(char*);

/* keyb.c */
void	xtcode(int);
void	biosword(int);

/* syskeys.c */
int	refusealtf4(void);
int	refusewinkeys(void);
int	hookkey(uint32_t, uint32_t);
int	altf4(int);
int	altf4word(int);
void	hookkeys(int);

/* qsort.c */
void	watcomqsort(void*, size_t, size_t, int (*)(const void*, const void*));

/* rand.c */
int	watcomrand(void);
void	watcomsrand(unsigned);
unsigned	watcomseed(void);

/* input.c */
int	usvkey(int, int);
void	vkcode(int, int);
void	vkkey(int, int);
void	KeyDown(void);
void	KeyUp(int32_t);
void	InitBindings(int32_t, uint32_t*, uint32_t*);
void	InitMenuBindings(int32_t, uint32_t*, uint32_t*);
void	ReadInputs(uint32_t);
int	keybound(uint32_t);
int	LastKeyBound(void);
void	SetPadButton(int, int);
int	TestPadButton(int);
uint32_t	GetBinding(int);
void	PadButton(int, int);
void	ClearInputs(void);
void	SetInputContext(int32_t);
int	AnyInput(void);
int32_t	GetBindInput(int);
int	padplay(void);

/* music.c */
void	MusicFileName(uint32_t, char*);
void	InitStream(Stream*);
int32_t	PlayStream(Stream*, uint32_t);
void	StopStream(Stream*);
void	PauseStream(Stream*);
void	ResumeStream(Stream*);
int	StreamPlaying(Stream*);
void	StreamVolume(Stream*, float);
int32_t	InitMusic(void);
void	FUN_00403980(void);
Stream*	StreamOfCode(uint32_t);
int32_t	StreamLength(Wavstream*, uint32_t);
Wavstream*	OpenStream(uint32_t);
void	SetMusicVolume(float);
void	SetVoiceVolume(float);
void	musicpause(int);
void	musicresume(int);

/* stream.c */
uint32_t	soundplay(char*, float);
void	soundstop(uint32_t);
int	soundvalid(uint32_t);
double	soundtime(uint32_t);
void	soundpause(uint32_t, int);
void	soundvolume(uint32_t, float);
void	soundtick(uint64_t);

/* sound.c */
void	soundinit(void);

/* wave.c */
void	wavetick(uint64_t);
void	wavestate(uint8_t*);

/* xmidi.c */
uint32_t	uldivide(uint32_t, uint32_t);
void	servedriver(void);
void	initdriver(Synth*, uint32_t, uint32_t, uint32_t, uint32_t);
void	shutdowndriver(char*);
uint32_t	statesize(void);
void	installcallback(void (*)(int32_t, int32_t));
void	cancelcallback(void);
int32_t	registerseq(uint8_t*, uint32_t, void*, uint8_t*);
void	releaseseqhandle(int32_t);
void	stopseq(int32_t);
void	startseq(int32_t);
void	resumeseq(int32_t);
int32_t	seqstatus(int32_t);
int32_t	beatcount(int32_t);
int32_t	barcount(int32_t);
void	mapseqchannel(int32_t, uint32_t, uint32_t);
int32_t	trueseqchannel(int32_t, uint32_t);
void	branchindex(int32_t, uint32_t);
int32_t	reltempo(int32_t);
int32_t	relvolume(int32_t);
void	setreltempo(int32_t, int32_t, uint32_t);
void	setrelvolume(int32_t, int32_t, uint32_t);
int32_t	controlval(int32_t, uint32_t, uint32_t);
void	setcontrolval(int32_t, uint32_t, uint32_t, uint32_t);
int32_t	channotes(int32_t, uint32_t);
uint8_t*	seqtimb(int32_t);
int32_t	lockchannel(void);
void	releasechannel(uint32_t);
void	xmidistate(uint8_t*);
void	xmidiseqstate(int32_t, uint8_t*);

/* yamaha.c */
void	yamahastate(uint8_t*);

/* awe.c: A32GFX.DLL's dead functions */
void	aweoutpw(uint32_t, uint32_t);
uint32_t	aweinpw(uint32_t);
uint32_t	awe32detect(uint32_t);
void	aweseteq(void);
void	aweinitfm(void);
void	awereleaseall(void);
uint32_t	awenoteoff(uint32_t, uint32_t);
uint32_t	aweclamp16(uint32_t, uint32_t, uint32_t);
uint32_t	aweclamp127(uint32_t);
uint32_t	awesearch(uint32_t);

/* emu8k.c */
void	emu8kreset(uint16_t*, void (*)(int32_t*, int));
void	emu8kout(uint32_t, uint32_t);
uint32_t	emu8kin(uint32_t);
void	emu8krun(uint64_t);
uint64_t	emu8kmade(void);

/* emu8kfx.c */
void	emu8kfxreset(void);
void	emu8kfxinit(uint16_t (*)[32], uint32_t);
void	emu8kfx(int32_t, int32_t, int32_t*, int32_t*);

/* oplio.c */
void	oplioreset(uint32_t);
void	oplportout(uint32_t, uint32_t);
uint32_t	oplportin(uint32_t);

/* midi.c */
void	oplwrite(uint32_t, uint32_t);
void	oplout(uint32_t, uint32_t);
uint32_t	oplin(uint32_t);
void	aweout(uint32_t, uint32_t);
uint32_t	awein(uint32_t);
int	midiinit(void);
void	midimix(int32_t, int32_t, float);
void	ClearMidi(void);
void	miditick(uint64_t);

/* the game's main, which sys/compat.h renames */
int	lbamain(int, char**);

/* the game's */
unsigned char*	Def_ReadString(unsigned char*, unsigned char*);
int32_t	Def_ReadValue2(unsigned char*, unsigned char*, int32_t*);
int32_t	Def_WriteValue(unsigned char*, unsigned char*, int32_t);
int32_t	Def_WriteString(unsigned char*, unsigned char*, unsigned char*);
void	ReadLbaWinSettings(void);
void	VoiceOggName(char*, uint32_t);
uint32_t	Load(char*, void*);
