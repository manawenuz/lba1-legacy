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

/* files.c */
int	isdir(const char*);
void	setpref(char*);
void	setdirs(char*, char**, int, char**, int);
int	bindpath(int, char*, char*, char*, int);
int	bindfile(int, char*, char*, char*, int);
int	bindtext(int, char*, const char*, char*, int);
int	setprogdir(const char*);
void	bindconfig(char*, const char*);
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
int32_t	OpenRead(char*);
int32_t	OpenWrite(char*);
uint32_t	Read(int32_t, void*, uint32_t);
uint32_t	Write(int32_t, void*, uint32_t);
void	Close(int32_t);
int32_t	Seek(int32_t, int32_t, int32_t);
uint32_t	FileSize(char*);

/* mem.c */
void	meminit(void);
void*	Malloc(int32_t);
void*	HostMalloc(int32_t);
void	Free(void*);

/* video.c */
void	videoinit(void);
void	PalMulti(int16_t, int16_t, uint8_t*);

/* sdl.c */
NORETURN FORMAT(1) void	fatal(char*, ...);
FORMAT(2) int	alert(int, char*, ...);
NORETURN void	portexit(int);
uint64_t	sdlnanos(void);
void	sdlsleep(uint64_t);
void	sdlshow(void);
void	sdlclose(void);
void	sdlpoll(void);

/* timer.c */
void	clockinit(void);
void	endrun(void);
void	holdterm(int);
void	pump(void);
void	idle(void);
uint64_t	pumps(void);
uint32_t	shown(void);
void	vsync(void);
void	framesync(void);

/* replay.c */
void	recordinput(char*);
void	playinput(char*);
int	playing(void);
void	keyin(int);
void	wordin(int);
void	replay(uint64_t);
void	sumto(char*);
void	shotat(uint32_t, uint32_t, uint32_t);
void	summed(uint32_t, uint64_t);

/* keyb.c */
void	xtcode(int);
void	biosword(int);

/* qsort.c */
void	watcomqsort(void*, size_t, size_t, int (*)(const void*, const void*));

/* rand.c */
int	watcomrand(void);
void	watcomsrand(unsigned);

/* sound.c */
void	soundinit(void);

/* the game's main, which sys/compat.h renames */
int	lbamain(int, char**);

/* the game's */
int32_t	Def_ReadValue2(unsigned char*, unsigned char*, int32_t*);
int32_t	Def_WriteValue(unsigned char*, unsigned char*, int32_t);
