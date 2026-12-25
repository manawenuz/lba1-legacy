# port.mk builds the game on SDL3 with gcc or clang, for the target that
# OS and ARCH name: the 1994 game's modules in C (GAME, LIBS, NEW and
# CARRIED, its assembly in their translations) and sys/'s, which stand
# for DOS, the PC and the CD's drivers on SDL3. The new C compiles with
# every warning an error, the old with sys/compat.h read first and its
# warnings off. Each Windows program links sys/lba.manifest, which makes
# its code page UTF-8, the code page of the paths SDL gives: lba.exe
# through sys/lba.rc, with its icon and its version information, the
# others through sys/manifest.rc.

# The compiler's command. gcc and clang take the processor as a flag on
# Linux, which a compiler for another refuses, and for 386 64-bit files
# and times in the C library's calls: stat refuses a file numbered past
# 32 bits, as a large disk numbers some. mingw-w64 names the
# architecture in the command, which CROSS= leaves to the shell's own
# tools on Windows itself (MSYS2's UCRT64). AddressSanitizer looks for
# no leak: the game and the libraries SDL loads keep memory to their
# end.
MINGW_386=i686-w64-mingw32
MINGW_amd64=x86_64-w64-mingw32
CROSS_windows=$(MINGW_$(ARCH))-
CROSS=$(CROSS_$(OS))
M_linux_386=-m32 -D_FILE_OFFSET_BITS=64 -D_TIME_BITS=64
M_linux_amd64=-march=x86-64
M_macos_arm64=-arch arm64
SANITIZE_ubsan=-fsanitize=undefined -fno-sanitize-recover=undefined
SANITIZE_asan=-fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer
export ASAN_OPTIONS?=detect_leaks=0
COMPILE=$(CROSS)$(CC) $(M_$(OS)_$(ARCH)) $(WARN_$(CC)) $(SANITIZE_$(SANITIZE))

# pkg-config finds SDL3: a Linux target the system's, the 32-bit one for
# 386 on a 64-bit Linux, and a Windows target the one make fetch unpacks
# into SDLDIR, whose stamp the objects that read its headers name, and
# SDL3.dll. A Windows program links SDL3's import library copied into
# the build's directory: GNU ld orders a PE's imports by the paths of
# their libraries, and this path, relative to the tree, gives the
# program the same bytes wherever the tree and SDLDIR lie.
PKG_CONFIG_linux_386=PKG_CONFIG_LIBDIR=/usr/lib/pkgconfig:/usr/lib/i386-linux-gnu/pkgconfig:/usr/share/pkgconfig pkg-config
PKG_CONFIG_linux_amd64=pkg-config
PKG_CONFIG_macos_arm64=pkg-config
PKG_CONFIG_windows_386=PKG_CONFIG_LIBDIR=$(SDLDIR)/$(MINGW_386)/lib/pkgconfig pkg-config
PKG_CONFIG_windows_amd64=PKG_CONFIG_LIBDIR=$(SDLDIR)/$(MINGW_amd64)/lib/pkgconfig pkg-config
PKG_CONFIG=$(PKG_CONFIG_$(OS)_$(ARCH))
SDLDEP_windows=$(SDL_OK)
SDLCFLAGS=$(shell $(PKG_CONFIG) --cflags sdl3)
SDLLIBS_windows=$(O)/libSDL3.dll.a
SDLLIBS=$(or $(SDLLIBS_$(OS)),$(shell $(PKG_CONFIG) --libs sdl3))

# The flags. Every compile writes the headers it read beside its object
# (-MMD) and names its files in its debug tables from the tree's root,
# and LBATMP's, SDL3's for Windows among them, as ../lba1-tmp
# (-ffile-prefix-map), so that a build's bytes are the same wherever the
# two lie. gcc takes the last map whose path starts a file's, so the
# maps go in their paths' order: of two paths where one starts the
# other, the longer last. CFLAGS are every module's, OLDFLAGS GAME's and
# LIBS', NEWFLAGS the others', DEFS_linux POSIX's declarations on Linux
# among them, and LD a program's link: on Linux it looks for SDL3 in its
# own directory before the system's, and on Windows it goes without the
# link's time in its header.
MAPS=$(foreach p,$(sort $(CURDIR) $(LBATMP)),\
	-ffile-prefix-map=$(p)=$(if $(filter $(CURDIR),$(p)),.,../lba1-tmp))
CFLAGS=-std=c99 -pedantic -O2 -g -funsigned-char -fno-strict-aliasing\
	-fwrapv $(MAPS) -MMD -MP -DCDROM=1
OLDFLAGS=-w -include sys/compat.h
DEFS_linux=-D_DEFAULT_SOURCE
NEWFLAGS=-Wall -Wextra -Werror $(DEFS_$(OS))
LD_linux=-Wl,-rpath,'$$ORIGIN'
LD_macos=-Wl,-rpath,@loader_path
LD_windows=-Wl,--no-insert-timestamp
LD=$(LD_$(OS)) $(LD_$(OS)_$(ARCH))

# A Windows program ends in .exe. lba.exe links as a windowed program
# (-mwindows) with its resources, the console programs with the manifest
# alone, and SDL3.dll lies beside them.
EXE_windows=.exe
EXE=$(EXE_$(OS))
GUI_windows=-mwindows
RES_windows=$(O)/sys/lba.res.o
MANIFEST_windows=$(O)/sys/manifest.res.o
MANIFEST=$(MANIFEST_$(OS))
DLL_windows=$(O)/SDL3.dll

# sys/'s files: PORT the layer on SDL3, sdl.c the one that reads SDL's.
# Nuked OPL3 (sys/nuked) and the MP3 and Ogg Vorbis decoders, dr_mp3
# (sys/drlibs) and stb_vorbis (sys/stb), build as published, their
# warnings off, dr_mp3.h as its implementation. ARRAYS hold
# sys/lba.cfg's text, the program's own, and sys/icon/lba.bmp's bytes,
# the window's icon, made into C at the build.
PORT=\
	sys/awe.o\
	sys/awedata.o\
	sys/cd.o\
	sys/compat.o\
	sys/emu8k.o\
	sys/emu8kfx.o\
	sys/emu8ktab.o\
	sys/files.o\
	sys/keyb.o\
	sys/mem.o\
	sys/midi.o\
	sys/modes.o\
	sys/oplio.o\
	sys/qsort.o\
	sys/rand.o\
	sys/replay.o\
	sys/wide.o\
	sys/sdl.o\
	sys/sound.o\
	sys/sys.o\
	sys/timer.o\
	sys/video.o\
	sys/wave.o\
	sys/xmidi.o\
	sys/yamaha.o\
	sys/cuts.o\
	sys/decode.o\
	sys/music.o\
	sys/stream.o\
	sys/cdimage.o\
	sys/install.o\
	sys/input.o\
	sys/syskeys.o\
	sys/shot.o\

OPL3=\
	sys/nuked/opl3.o\

DECODE=\
	sys/drlibs/dr_mp3.o\
	sys/stb/stb_vorbis.o\

ARRAYS=\
	sys/lbacfg.o\
	sys/lbabmp.o\

# The program's objects, the game's in their link order, and NEWOFILES,
# those of the new C, the tests and the tools.
OFILES=$(addprefix $(O)/,$(GAME) $(LIBS) $(NEW) $(CARRIED) $(PORT) $(OPL3) $(DECODE) $(ARRAYS))
NEWOFILES=$(addprefix $(O)/,$(NEW) $(CARRIED) $(filter-out test/sdltest.o test/scaletest.o,$(TESTS:%=test/%.o))\
	tools/lbasave.o tools/pcm.o)

# TESTS lists the unit tests.
TESTS=\
	emu8ktest\
	inputtest\
	cfgtest\
	filestest\
	syskeystest\
	widetest\
	clocktest\
	installtest\
	cdimagetest\
	dectest\
	badfiles\
	miditest\
	sdltest\
	scaletest\

# The unit tests' objects, each list the test's own first, and those of
# the two tools built beside the game.

# emu8ktest: the EMU8000 against its documents (test/emu8ktest.c).
EMU8KTEST=\
	test/emu8ktest.o\
	sys/emu8k.o\
	sys/emu8kfx.o\
	sys/emu8ktab.o\

# inputtest: the Classic's input, its keys' virtual keys and the inputs
# its bindings give, read from lba.cfg (test/inputtest.c).
INPUTTEST=\
	test/inputtest.o\
	lib386/lib_sys/def_file.o\
	lib386/lib_sys/loadmall.o\
	lib386/lib_sys/settings.o\
	sources/input.o\
	sys/compat.o\
	sys/files.o\
	sys/input.o\
	sys/mem.o\
	sys/cdimage.o\
	sys/decode.o\

# cfgtest: lba.cfg's reading and writing, through the port's files, its
# switches, LbaWin's settings and the music's sources it asks for.
CFGTEST=\
	test/cfgtest.o\
	lib386/lib_sys/def_file.o\
	lib386/lib_sys/loadmall.o\
	lib386/lib_sys/settings.o\
	sys/compat.o\
	sys/files.o\
	sys/mem.o\
	sys/modes.o\
	sys/cdimage.o\
	sys/decode.o\
	sys/lbacfg.o\

# filestest: the preferences' files, held in memory and put on the disk
# by a writer, the test standing in for its thread.
FILESTEST=\
	test/filestest.o\
	lib386/lib_sys/def_file.o\
	lib386/lib_sys/loadmall.o\
	sys/compat.o\
	sys/files.o\
	sys/mem.o\
	sys/cdimage.o\
	sys/decode.o\

# syskeystest: sys/syskeys.c's answers to Alt+F4 and the Windows keys,
# the hook's and the game's, held to what each event must give
# (test/syskeystest.c).
SYSKEYSTEST=\
	test/syskeystest.o\
	sys/syskeys.o\

# widetest: sys/wide.c's screenwidth, the wide screen's width held to
# the display's shape (test/widetest.c).
WIDETEST=\
	test/widetest.o\
	sys/wide.o\

# clocktest: sys/timer.c's clock driven as the game drives it, the
# retraces each loop of its calls waits for (test/clocktest.c).
CLOCKTEST=\
	test/clocktest.o\
	sys/timer.o\

# installtest: the install the port finds where it starts, and the
# game's files through its binds.
INSTALLTEST=\
	test/installtest.o\
	sys/install.o\
	sys/files.o\
	sys/compat.o\
	sys/cdimage.o\
	sys/decode.o\
	sys/lbacfg.o\

# cdimagetest: a CD's image read as the CD.
CDIMAGETEST=\
	test/cdimagetest.o\
	sys/files.o\
	sys/compat.o\
	sys/cdimage.o\
	sys/decode.o\

# dectest: a music file sought, held to its reading from the start, on
# MP3 and Ogg Vorbis files of the test's own (test/dectest.c).
DECTEST=\
	test/dectest.o\
	sys/decode.o\

# badfiles: damaged images and music files given to their readers
# (test/badfiles.c).
BADFILES=\
	test/badfiles.o\
	sys/files.o\
	sys/compat.o\
	sys/cdimage.o\
	sys/decode.o\

# miditest: the music's bank and tunes, whole and damaged, given to
# sys/midi.c, the OPL3's driver and the sequencer (test/miditest.c).
MIDITEST=\
	test/miditest.o\
	sys/midi.o\
	sys/xmidi.o\
	sys/yamaha.o\
	sys/oplio.o\

# scaletest: SDL's renderers' scale modes, which sys/sdl.c gives the
# screen, held to what each must give (test/scaletest.c).
SCALETEST=\
	test/scaletest.o\

# sdltest: sys/sdl.c held to what each of SDL's events must give, on
# SDL's offscreen video and its virtual gamepads (test/sdltest.c).
SDLTEST=\
	test/sdltest.o\
	sys/sdl.o\
	sys/lbabmp.o\

# pcm: a music file decoded as the port decodes it.
PCM=\
	tools/pcm.o\
	sys/decode.o\

# lbasave: a save written as another version of the game writes it
# (tools/lbasave.c), with LBA2's packer of the saves and the places the
# scenes' scripts rewrite.
LBASAVE=\
	tools/lbasave.o\
	lib386/lib_sys/lzss.o\
	lib386/lib_sys/compress.o\
	sources/patch.o\

# all builds the game, lba.cfg beside it, the unit tests and the tools.
all: $(O)/lba$(EXE) $(O)/lba.cfg $(DLL_$(OS)) $(TESTS:%=$(O)/%$(EXE))\
	$(O)/pcm$(EXE) $(O)/lbasave$(EXE)

# The game links SDL3, and on Windows its resources.
$(O)/lba$(EXE): $(OFILES) $(RES_$(OS)) $(SDLLIBS_$(OS))
	$(COMPILE) $(GUI_$(OS)) $(LD) -o $@ $(OFILES) $(RES_$(OS)) $(SDLLIBS) -lm

# sys/lba.cfg beside the program, which a run reads after the
# preferences and the game's directories.
$(O)/lba.cfg: sys/lba.cfg
	@mkdir -p $(@D)
	cp $< $@

# SDL3.dll beside a Windows program, and its import library in the
# build's directory.
$(O)/SDL3.dll: $(SDL_OK)
	@mkdir -p $(@D)
	cp $(SDLDIR)/$(MINGW_$(ARCH))/bin/SDL3.dll $@

$(O)/libSDL3.dll.a: $(SDL_OK)
	@mkdir -p $(@D)
	cp $(SDLDIR)/$(MINGW_$(ARCH))/lib/libSDL3.dll.a $@

# The distribution holds the game, lbasave and lba.cfg, the tree's
# README.md, USAGE.md and licence and those of the code it carries, and
# SDL3 with its own, make fetch's on Windows and make sdl's on Linux.
# The game comes last, its file the folder's.
SDLLIB_windows=$(DLL_windows)
SDLLIB_linux=$(SDLSO)/$(ARCH)/libSDL3.so.0
SDLLICENCE_windows=$(SDLDIR)/$(MINGW_$(ARCH))/share/licenses/SDL3/LICENSE.txt
SDLLICENCE_linux=$(SDLSO)/LICENSE.txt
SDLSTAMP_windows=$(DLL_windows) $(SDL_OK)
SDLSTAMP_linux=$(SDLSO_OK)
$(D)/lba$(EXE): $(O)/lba$(EXE) $(O)/lbasave$(EXE) $(O)/lba.cfg $(SDLSTAMP_$(OS)) README.md USAGE.md LICENSE\
	sys/nuked/LICENSE sys/drlibs/LICENSE sys/stb/LICENSE lib386/lib_midi/ail32/license sys/icon/LICENSE\
	sys/icon/README.md
	rm -rf $(D) && mkdir -p $(D)
	cp $(O)/lbasave$(EXE) $(O)/lba.cfg $(SDLLIB_$(OS)) README.md USAGE.md LICENSE $(D)/
	cp sys/nuked/LICENSE $(D)/LICENSE.nuked
	cp sys/drlibs/LICENSE $(D)/LICENSE.drlibs
	cp sys/stb/LICENSE $(D)/LICENSE.stb
	cp lib386/lib_midi/ail32/license $(D)/LICENSE.ail32
	cp sys/icon/LICENSE $(D)/LICENSE.icon
	cp sys/icon/README.md $(D)/README.icon.md
	cp $(SDLLICENCE_$(OS)) $(D)/LICENSE.SDL3
	cp $(O)/lba$(EXE) $@

# tools/pack.py writes the folder as an archive whose files take DATE,
# so that the same folder gives the same bytes.
$(ARCHIVE): $(D)/lba$(EXE) tools/pack.py
	python3 -I tools/pack.py -t $(DATE) $(D) $@

# dist builds the distribution and its archive.
dist: $(D)/lba$(EXE) $(ARCHIVE)

# The console programs: the unit tests and the tools.
LINK=$(COMPILE) $(LD) -o $@ $^

$(O)/emu8ktest$(EXE): $(addprefix $(O)/,$(EMU8KTEST)) $(MANIFEST)
	$(LINK) -lm

$(O)/inputtest$(EXE): $(addprefix $(O)/,$(INPUTTEST) $(DECODE)) $(MANIFEST)
	$(LINK) -lm

$(O)/cfgtest$(EXE): $(addprefix $(O)/,$(CFGTEST) $(DECODE)) $(MANIFEST)
	$(LINK) -lm

$(O)/filestest$(EXE): $(addprefix $(O)/,$(FILESTEST) $(DECODE)) $(MANIFEST)
	$(LINK) -lm

$(O)/syskeystest$(EXE): $(addprefix $(O)/,$(SYSKEYSTEST)) $(MANIFEST)
	$(LINK)

$(O)/widetest$(EXE): $(addprefix $(O)/,$(WIDETEST)) $(MANIFEST)
	$(LINK)

$(O)/clocktest$(EXE): $(addprefix $(O)/,$(CLOCKTEST)) $(MANIFEST)
	$(LINK)

$(O)/installtest$(EXE): $(addprefix $(O)/,$(INSTALLTEST) $(DECODE)) $(MANIFEST)
	$(LINK) -lm

$(O)/cdimagetest$(EXE): $(addprefix $(O)/,$(CDIMAGETEST) $(DECODE)) $(MANIFEST)
	$(LINK) -lm

$(O)/dectest$(EXE): $(addprefix $(O)/,$(DECTEST) $(DECODE)) $(MANIFEST)
	$(LINK) -lm

$(O)/badfiles$(EXE): $(addprefix $(O)/,$(BADFILES) $(DECODE)) $(MANIFEST)
	$(LINK) -lm

$(O)/miditest$(EXE): $(addprefix $(O)/,$(MIDITEST)) $(MANIFEST)
	$(LINK) -lm

$(O)/sdltest$(EXE): $(addprefix $(O)/,$(SDLTEST)) $(MANIFEST) $(SDLLIBS_$(OS))
	$(COMPILE) $(LD) -o $@ $(addprefix $(O)/,$(SDLTEST)) $(MANIFEST) $(SDLLIBS)

$(O)/scaletest$(EXE): $(addprefix $(O)/,$(SCALETEST)) $(MANIFEST) $(SDLLIBS_$(OS))
	$(COMPILE) $(LD) -o $@ $(addprefix $(O)/,$(SCALETEST)) $(MANIFEST) $(SDLLIBS)

$(O)/pcm$(EXE): $(addprefix $(O)/,$(PCM) $(DECODE)) $(MANIFEST)
	$(LINK) -lm

$(O)/lbasave$(EXE): $(addprefix $(O)/,$(LBASAVE)) $(MANIFEST)
	$(LINK)

# livemusic.so: test/livemusic's preload, which watches the music's
# stream in play and stalls the game, on Linux alone, as Wine's builds
# refuse a preload.
$(O)/livemusic.so: test/livemusic.c
	@mkdir -p $(@D)
	$(COMPILE) $(CFLAGS) $(NEWFLAGS) $(SDLCFLAGS) -fPIC -shared -o $@ $< $(SDLLIBS) -ldl

# sys/'s files, sdl.c the one that reads SDL's headers.
$(addprefix $(O)/,$(PORT)): $(O)/%.o: %.c
	@mkdir -p $(@D)
	$(COMPILE) $(CFLAGS) $(NEWFLAGS) $(if $(filter sys/sdl,$*),$(SDLCFLAGS))\
		-c -o $@ $<

# sdl.c reads SDL's headers.
$(O)/sys/sdl.o: $(SDLDEP_$(OS))

# dr_mp3 as published, dr_mp3.h compiled as its implementation.
$(O)/sys/drlibs/dr_mp3.o: sys/drlibs/dr_mp3.h
	@mkdir -p $(@D)
	$(COMPILE) $(CFLAGS) -w -x c -DDR_MP3_IMPLEMENTATION -c -o $@ $<

# Nuked OPL3 and stb_vorbis as published, an Ogg file's comments skipped
# and stb_vorbis's assertions, which a damaged file fails, left out.
$(addprefix $(O)/,$(OPL3) sys/stb/stb_vorbis.o): $(O)/%.o: %.c
	@mkdir -p $(@D)
	$(COMPILE) $(CFLAGS) -w -DSTB_VORBIS_NO_COMMENTS -DNDEBUG -c -o $@ $<

# sys/lba.cfg's and sys/icon/lba.bmp's bytes as C arrays, lbacfg and
# lbabmp (sys/dat.h), a 0 after their bytes.
$(O)/sys/lbacfg.c: sys/lba.cfg
$(O)/sys/lbabmp.c: sys/icon/lba.bmp
$(O)/sys/lbacfg.c $(O)/sys/lbabmp.c:
	@mkdir -p $(@D)
	od -An -v -tx1 $< >$@.od
	{ echo '#include <stdint.h>' &&\
		echo 'uint8_t $(basename $(@F))[] = {' &&\
		sed 's/[0-9a-f][0-9a-f]/0x&,/g' $@.od &&\
		echo '0x00};' &&\
		echo 'uint32_t n$(basename $(@F)) = sizeof $(basename $(@F)) - 1;'; } >$@
	rm -f $@.od

$(addprefix $(O)/,$(ARRAYS)): $(O)/%.o: $(O)/%.c
	$(COMPILE) $(CFLAGS) $(NEWFLAGS) -c -o $@ $<

# GAME and LIBS, the 1994 code.
$(addprefix $(O)/,$(GAME) $(LIBS)): $(O)/%.o: %.c
	@mkdir -p $(@D)
	$(COMPILE) $(CFLAGS) $(OLDFLAGS) -c -o $@ $<

# NEW, CARRIED, the unit tests and the tools.
$(NEWOFILES): $(O)/%.o: %.c
	@mkdir -p $(@D)
	$(COMPILE) $(CFLAGS) $(NEWFLAGS) -c -o $@ $<

# sdltest and scaletest read SDL's headers.
$(O)/test/sdltest.o $(O)/test/scaletest.o: $(O)/test/%.o: test/%.c $(SDLDEP_$(OS))
	@mkdir -p $(@D)
	$(COMPILE) $(CFLAGS) $(NEWFLAGS) $(SDLCFLAGS) -c -o $@ $<

# The Windows programs' resources: lba.exe's (sys/lba.rc) the manifest,
# the icon and the version information, the others' (sys/manifest.rc)
# the manifest alone.
$(O)/sys/lba.res.o: sys/icon/lba.ico
$(O)/sys/%.res.o: sys/%.rc sys/lba.manifest
	@mkdir -p $(@D)
	$(CROSS)windres -O coff -o $@ $<

# test runs what needs the tree alone: the unit tests (test/unit), the
# game's start without its files (test/nodata), lbasave's saves
# (test/lbasave check) and lbapatch's refusals (test/lbapatch refuse).
test: all
	test/unit $(O)
	test/nodata -x $(O)/lba$(EXE)
	test/lbasave check -x $(O)/lbasave$(EXE)
	test/lbapatch refuse

# check runs lint and test, then the tests on the game's files that
# LBATMP holds: the oracles, where tools/extract has put the CD's
# program and drivers there, and the build's (test/check), which preload
# livemusic.so on Linux.
CHECKDEPS_linux=$(O)/livemusic.so
check: lint test $(if $(wildcard $(LBATMP)/elf/lba.elf),oraclecheck) $(CHECKDEPS_$(OS))
	test/check $(O)

-include $(wildcard $(O)/*.d $(O)/*/*.d $(O)/*/*/*.d $(O)/*/*/*/*.d $(O)/*/*/*/*/*.d)
