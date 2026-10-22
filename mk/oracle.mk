# oracle.mk builds the oracles into build/oracle. An oracle gives the
# machine code of a 1990s program and the port's C the same input and
# stops where the two part. It maps LBA.EXE, a driver of the CD's or a
# DOS build at its own addresses, so it is a 32-bit program linked above
# them. The head of its source in tools/oracle is its manual.
#
#	oracle		LBA.EXE's functions against ours
#	asmoracle	a DOS build's assembly against its translations into C
#	asmoracle-asan	the same under AddressSanitizer
#	fmoracle	the CD's OPL3 driver against sys/xmidi.c and sys/yamaha.c
#	aweoracle	the CD's AWE32 driver against sys/xmidi.c and sys/awe.c
#	waveoracle	the samples' drivers against sys/wave.c
#
# The others give a module of a DOS build a model of the PC's hardware
# (tools/oracle/pc.c) and hold it to the module of sys/ in its place:
#
#	cdoracle	the CD through MSCDEX (sys/cd.c)
#	keyoracle	the keyboard on the 8042 (sys/keyb.c)
#	timeoracle	the timer on the PIT (sys/timer.c)
#	vgaoracle	the screen on VESA and the VGA (sys/video.c)
#	fileoracle	the files through DOS (sys/files.c)
#	memoracle	the memory through DPMI (sys/mem.c)
#	mixoracle	the mixer on the CT1745 (sys/sound.c)
#	ailoracle	the music through AIL/32 on the OPL3 (sys/midi.c)

ORACLE=build/oracle
# -Werror lies in ORACLECC: a build that gives a compiler of its own
# takes a warning and goes on.
ORACLECC=gcc -Werror
ORACLECFLAGS=-m32 -std=c99 -pedantic -Wall -Wextra -O2 -g -mstackrealign -D_DEFAULT_SOURCE -DCDROM=1 -Isys
ORACLELDFLAGS=-m32 -no-pie
ORACLEPORTFLAGS=-funsigned-char -fno-strict-aliasing -fwrapv

ORACLESRC=\
	tools/oracle/oracle.c\
	sys/rand.c\
	sys/qsort.c\

FMSRC=\
	tools/oracle/fmoracle.c\
	tools/oracle/dll.c\
	tools/oracle/suite.c\
	sys/xmidi.c\
	sys/yamaha.c\
	sys/oplio.c\
	lib386/lib_sys/expand.c\

AWESRC=\
	tools/oracle/aweoracle.c\
	tools/oracle/dll.c\
	tools/oracle/suite.c\
	sys/xmidi.c\
	sys/awe.c\
	sys/awedata.c\
	sys/emu8k.c\
	sys/emu8kfx.c\
	sys/emu8ktab.c\
	lib386/lib_sys/expand.c\

WAVESRC=\
	tools/oracle/waveoracle.c\
	tools/oracle/dll.c\
	tools/oracle/abi.c\
	sys/wave.c\
	lib386/lib_sys/expand.c\

CDSRC=\
	tools/oracle/cdoracle.c\
	tools/oracle/pc.c\
	tools/oracle/dll.c\
	tools/oracle/abi.c\
	sys/cd.c\
	sys/files.c\
	sys/cdimage.c\
	sys/compat.c\
	lib386/lib_sys/expand.c\

KEYSRC=\
	tools/oracle/keyoracle.c\
	tools/oracle/pc.c\
	tools/oracle/dll.c\
	tools/oracle/abi.c\
	sys/keyb.c\
	lib386/lib_sys/expand.c\

TIMESRC=\
	tools/oracle/timeoracle.c\
	tools/oracle/pc.c\
	tools/oracle/dll.c\
	tools/oracle/abi.c\
	sys/timer.c\
	lib386/lib_sys/expand.c\

FILESRC=\
	tools/oracle/fileoracle.c\
	tools/oracle/dosfs.c\
	tools/oracle/pc.c\
	tools/oracle/dll.c\
	tools/oracle/abi.c\
	sys/files.c\
	sys/cdimage.c\
	sys/compat.c\
	lib386/lib_sys/expand.c\

MIXSRC=\
	tools/oracle/mixoracle.c\
	tools/oracle/pc.c\
	tools/oracle/dll.c\
	tools/oracle/abi.c\
	sys/sound.c\
	sys/compat.c\
	lib386/lib_sys/expand.c\

AILSRC=\
	tools/oracle/ailoracle.c\
	tools/oracle/dosfs.c\
	tools/oracle/pc.c\
	tools/oracle/dll.c\
	tools/oracle/abi.c\
	sys/midi.c\
	sys/xmidi.c\
	sys/yamaha.c\
	sys/oplio.c\
	lib386/lib_sys/expand.c\

MEMSRC=\
	tools/oracle/memoracle.c\
	tools/oracle/pc.c\
	tools/oracle/dll.c\
	tools/oracle/abi.c\
	sys/mem.c\
	lib386/lib_sys/expand.c\

VGASRC=\
	tools/oracle/vgaoracle.c\
	tools/oracle/pc.c\
	tools/oracle/dll.c\
	tools/oracle/abi.c\
	sys/video.c\
	sys/timer.c\
	sources/mcga.c\
	lib386/lib_sys/expand.c\

ASMSRC=\
	tools/oracle/asmoracle.c\
	tools/oracle/abi.c\
	tools/oracle/afunc.c\
	tools/oracle/atrigo.c\
	tools/oracle/aanim.c\
	tools/oracle/asvga.c\
	tools/oracle/agrille.c\
	sources/grille_a.c\
	tools/oracle/amisc.c\
	sources/balance.c\
	lib386/lib_sys/hqr.c\
	sources/adfli_a.c\
	sources/cpymask.c\
	sources/fire.c\
	sources/func.c\
	sources/mcga.c\
	lib386/lib_3d/p_func.c\
	lib386/lib_3d/p_trigo.c\
	lib386/lib_3d/p_anim.c\
	lib386/lib_3d/p_ob_iso.c\
	lib386/lib_3d/p_sintab.c\
	lib386/lib_sys/expand.c\
	lib386/lib_sys/buffer_a.c\
	lib386/lib_svga/s_line.c\
	lib386/lib_svga/s_box.c\
	lib386/lib_svga/s_block.c\
	lib386/lib_svga/s_screen.c\
	lib386/lib_svga/graph_a.c\
	lib386/lib_svga/graphmsk.c\
	lib386/lib_svga/mask_a.c\
	lib386/lib_svga/font_a.c\
	lib386/lib_svga/s_poly.c\
	lib386/lib_svga/s_fillv.c\
	lib386/lib_svga/texture.c\

# the headers the oracles read, the game's, the port's and their own,
# so that a change of one builds every oracle again
ORACLEHDR=$(wildcard sources/*.h sources/*.def sys/*.h sys/nuked/*.h lib386/*/*.h tools/oracle/*.h)

# oracles builds the oracles.
oracles: $(ORACLE)/oracle $(ORACLE)/fmoracle $(ORACLE)/aweoracle $(ORACLE)/waveoracle\
	$(ORACLE)/cdoracle $(ORACLE)/keyoracle $(ORACLE)/timeoracle $(ORACLE)/vgaoracle\
	$(ORACLE)/fileoracle $(ORACLE)/mixoracle $(ORACLE)/memoracle $(ORACLE)/ailoracle\
	$(ORACLE)/asmoracle

# asan builds asmoracle-asan.
asan: $(ORACLE)/asmoracle-asan

$(ORACLE)/oracle: $(ORACLESRC) $(ORACLEHDR)
	@mkdir -p $(@D)
	$(ORACLECC) $(ORACLECFLAGS) $(ORACLELDFLAGS) -o $@ $(ORACLESRC)

$(ORACLE)/fmoracle: $(FMSRC) $(ORACLEHDR)
	@mkdir -p $(@D)
	$(ORACLECC) $(ORACLECFLAGS) $(ORACLEPORTFLAGS) $(ORACLELDFLAGS) -o $@ $(FMSRC)

$(ORACLE)/aweoracle: $(AWESRC) $(ORACLEHDR)
	@mkdir -p $(@D)
	$(ORACLECC) $(ORACLECFLAGS) $(ORACLEPORTFLAGS) $(ORACLELDFLAGS) -o $@ $(AWESRC)

$(ORACLE)/waveoracle: $(WAVESRC) $(ORACLEHDR)
	@mkdir -p $(@D)
	$(ORACLECC) $(ORACLECFLAGS) $(ORACLEPORTFLAGS) $(ORACLELDFLAGS) -o $@ $(WAVESRC)

$(ORACLE)/cdoracle: $(CDSRC) $(ORACLEHDR)
	@mkdir -p $(@D)
	$(ORACLECC) $(ORACLECFLAGS) $(ORACLEPORTFLAGS) $(ORACLELDFLAGS) -o $@ $(CDSRC)

$(ORACLE)/keyoracle: $(KEYSRC) $(ORACLEHDR)
	@mkdir -p $(@D)
	$(ORACLECC) $(ORACLECFLAGS) $(ORACLEPORTFLAGS) $(ORACLELDFLAGS) -o $@ $(KEYSRC)

$(ORACLE)/timeoracle: $(TIMESRC) $(ORACLEHDR)
	@mkdir -p $(@D)
	$(ORACLECC) $(ORACLECFLAGS) $(ORACLEPORTFLAGS) $(ORACLELDFLAGS) -o $@ $(TIMESRC)

$(ORACLE)/vgaoracle: $(VGASRC) $(ORACLEHDR)
	@mkdir -p $(@D)
	$(ORACLECC) $(ORACLECFLAGS) $(ORACLEPORTFLAGS) $(ORACLELDFLAGS) -o $@ $(VGASRC)

$(ORACLE)/fileoracle: $(FILESRC) $(ORACLEHDR)
	@mkdir -p $(@D)
	$(ORACLECC) $(ORACLECFLAGS) $(ORACLEPORTFLAGS) $(ORACLELDFLAGS) -o $@ $(FILESRC)

$(ORACLE)/mixoracle: $(MIXSRC) $(ORACLEHDR)
	@mkdir -p $(@D)
	$(ORACLECC) $(ORACLECFLAGS) $(ORACLEPORTFLAGS) $(ORACLELDFLAGS) -o $@ $(MIXSRC) -lm

$(ORACLE)/memoracle: $(MEMSRC) $(ORACLEHDR)
	@mkdir -p $(@D)
	$(ORACLECC) $(ORACLECFLAGS) $(ORACLEPORTFLAGS) $(ORACLELDFLAGS) -o $@ $(MEMSRC)

$(ORACLE)/ailoracle: $(AILSRC) $(ORACLEHDR)
	@mkdir -p $(@D)
	$(ORACLECC) $(ORACLECFLAGS) $(ORACLEPORTFLAGS) $(ORACLELDFLAGS) -o $@ $(AILSRC)

# asmoracle's objects apart, so that a change of one file, a mutant's,
# compiles that file alone
ASMOBJ=$(ASMSRC:%.c=$(ORACLE)/asm/%.o)

$(ORACLE)/asm/%.o: %.c
	@mkdir -p $(@D)
	$(ORACLECC) $(ORACLECFLAGS) $(ORACLEPORTFLAGS) -MMD -MP -c -o $@ $<

$(ORACLE)/asmoracle: $(ASMOBJ)
	$(ORACLECC) $(ORACLELDFLAGS) -o $@ $(ASMOBJ) -lm

# asmoracle under AddressSanitizer, its objects apart: a read or write
# of a translation past an array, which no test reads back, fails it
# (tools/mutate.py's second test). The fixes case reads beside
# TabVerticG on purpose, which it reports.
ASANFLAGS=-fsanitize=address -fno-omit-frame-pointer
ASANOBJ=$(ASMSRC:%.c=$(ORACLE)/asan/%.o)

$(ORACLE)/asan/%.o: %.c
	@mkdir -p $(@D)
	$(ORACLECC) $(ORACLECFLAGS) $(ORACLEPORTFLAGS) $(ASANFLAGS) -MMD -MP -c -o $@ $<

$(ORACLE)/asmoracle-asan: $(ASANOBJ)
	$(ORACLECC) $(ORACLELDFLAGS) $(ASANFLAGS) -o $@ $(ASANOBJ) -lm

# oraclecheck runs the oracles on the game's files in LBATMP: LBA.EXE's
# image and the CD's drivers as tools/extract writes them.
oraclecheck: $(ORACLE)/oracle $(ORACLE)/fmoracle $(ORACLE)/aweoracle $(ORACLE)/waveoracle
	$(ORACLE)/oracle $(LBATMP)/elf/lba.elf re/lba.exe.sym
	$(ORACLE)/fmoracle $(LBATMP)/elf/dll/a32sp2fm.elf $(GAMEDIR)/MIDI_SB.HQR $(GAMEDIR)/SAMPLE.OPL
	$(ORACLE)/aweoracle $(LBATMP)/elf/dll/a32gfx.elf $(GAMEDIR)/MIDI_MI.HQR $(GAMEDIR)/MIDI_SB.HQR -
	$(ORACLE)/waveoracle -g $(GAMEDIR) $(LBATMP)/elf/dll/w_sb16.elf re/w_sb16.dll.sym

-include $(ASMOBJ:.o=.d) $(ASANOBJ:.o=.d)
