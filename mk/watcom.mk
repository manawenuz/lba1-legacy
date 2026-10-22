# watcom.mk builds the 1994 game for DOS. LBA.EXE's code is that of
# Watcom C 9.01d, but lib_midi's of Watcom C 9.5, and of MASM 6.11 but
# cdrom.asm's of Turbo Assembler 3.1, and the CD's wave drivers come from
# Watcom C/C++ 10.0a's wlink. CC=openwatcom builds it with OpenWatcom 2
# ($(WATCOM)) and JWasm ($(DOSAS)), CC=watcom with those five in DOSBox
# (dos/watcom, $(W901), $(W95), $(MASM), $(TASM), $(W100A)), each
# tool where make fetch puts it (mk/fetch.mk). CC=watcom builds LBA.EXE's
# code, and with FIXES=1 the fixes of its faults, which the code holds
# under #ifdef FIXES (IFDEF FIXES in the assembly). CC=openwatcom takes
# them always, as OpenWatcom's code needs two of them to run. The C takes
# Watcom's /oeaxt /zp2 /4s /s with WATCOM9, CDROM and DOS defined, and
# dos/compat.h read first. The assembly takes the 1994 makefiles' flags,
# /Cx /Zm and NoLanguage=SYSCALL, lib_cd.mak's for cdrom.asm, JWasm's -Zg
# laying out frames as MASM did, and AIL/32 is assembled as a32wr.mak
# does. A module whose .asm is in the tree is built from it, as LBA.EXE
# linked the assembly, any other from its .c. The game's objects link in
# LBA.EXE's order and the libraries' members in the 1994 makefiles',
# s_mouse aside, which the game never reaches, so that the members it
# reaches are the ones linked. The program, PROGRAM, is lba0.exe, the
# 1994 makefile's own name, with its map, lba0.sym and lba0.elf
# (tools/wmap2sym.py, tools/le2elf.py), and lba0.sums, the SHA-256 of
# the exe and of the wave drivers, then each symbol's sum
# (tools/lecmp.py -s), which make test compares with dos/$(CC).sums, or
# with FIXES=1 dos/watcom-fixes.sums. Each driver comes with its map,
# its .sym and its .elf, which make test runs through waveoracle,
# W_SB16.DLL against sys/wave.c.

DOSAS=$(JWASMEXE)
# the variables wcc386, jwasm and wlink read options or paths from
unexport WCC386 JWASM WLINK_LNK LIB INCLUDE

# FIXES where the build takes the fixes
DOSFIXES=$(if $(or $(FIXES),$(filter openwatcom,$(CC))),FIXES)
DOSASFLAGS=-c -q -X -Cx -Zg -W0 -Sa -DNoLanguage=SYSCALL -Djumps= $(DOSFIXES:%=-D%)

DOSGAME=$(addprefix sources/,\
	version perso object global flipbox diskfunc grille_a fiche extra\
	incrust grille func cpymask balance message ambiance fire gamemenu\
	geretrak gerelife holomap adfli_a playfla mcga $(if $(DOSFIXES),gridfix textfix))
DOSSYS=$(addprefix lib386/lib_sys/,\
	files malloc loadmall loadsave def_file system timer_a timer buffer_a\
	divers keyb keyboard expand hq_ress hqr dllload adeline hq_mem hq_r_m\
	files_a)
DOSSVGA=$(addprefix lib386/lib_svga/,\
	initmode initsvga graph_a s_text s_string mask_a font_a s_screen\
	s_block s_block2 s_pal s_plot s_box s_line s_poly s_fillv s_mousea\
	rect zoom maskgph graphmsk s_phys texture s_block3 lbm pcx s_dll vesa\
	gif)
DOS3D=$(addprefix lib386/lib_3d/,p_sintab p_anim p_ob_iso p_trigo p_func)
DOSMIX=lib386/lib_mix/mixer lib386/lib_mix/mixer_i
DOSWAVE=lib386/lib_samp/wave lib386/lib_samp/wave_i
DOSMIDI=lib386/lib_midi/midi lib386/lib_midi/ail32/ail32
DOSCD=lib386/lib_cd/cdrom

DOSMOD=$(DOSGAME) $(DOSSYS) $(DOSSVGA) $(DOS3D) $(DOSMIX) $(DOSWAVE)\
	$(DOSMIDI) $(DOSCD)
DOSASM=$(foreach m,$(DOSMOD),$(if $(wildcard $(m).asm),$(m)))
DOSC=$(filter-out $(DOSASM),$(DOSMOD))

# The assemblers: OpenWatcom's build assembles every module with JWasm,
# and Watcom C 9's assembles them as LBA.EXE's were, in dos/watcom's
# DOSBox: cdrom.asm (DOSTASM) with Turbo Assembler 3.1, the others
# (DOSML) with MASM 6.11.
DOSTASM=lib386/lib_cd/cdrom
DOSML=$(filter-out $(DOSTASM),$(DOSASM))
DOSINC=$(wildcard lib386/*/*.ash lib386/*/*/*.inc lib386/*/*/*.mac)

# The wave drivers, made from lib_samp/wave_a.asm as its wave_dll.mak
# makes them: those the CD ships but W_GUS.DLL, which links Gravis' SDK,
# and the three more of the North American CD, each an OS/2 LX DLL in
# $(O), where tools/dosrun takes them in place of the CD's.
DOSDLL=w_sb w_sb2 w_sbpro w_sb16 w_sb16_8 w_sb16_m w_sb16_s w_pas w_pas16\
	w_mwss w_gold
w_sb_DEFS=-DSBLASTER1
w_sb2_DEFS=-DSBLASTER
w_sbpro_DEFS=-DSBPRO
w_sb16_DEFS=-DSB16 -DSTEREO -DSAMPLE16BIT
w_sb16_8_DEFS=-DSB16 -DSTEREO
w_sb16_m_DEFS=-DSB16 -DSAMPLE16BIT
w_sb16_s_DEFS=-DSB16 -DSTEREO -DSAMPLE16BIT -DSURROUND
w_pas_DEFS=-DPAS
w_pas16_DEFS=-DPAS16
w_mwss_DEFS=-DMWSS
w_gold_DEFS=-DGOLD

# DOSQSORT is OpenWatcom's copy of Watcom C 9.01's qsort, and DOS9SRC
# the sources Watcom C 9 compiles, from a copy in $(O)/src.
DOSQSORT=sys/qsort
DOS9SRC=$(DOSC:%=%.c) dos/compat.h\
	$(wildcard sources/*.h sources/*.def lib386/*/*.h lib386/*/*/*.h)
PROGRAM=$(O)/lba0.exe

# all builds the program, the wave drivers, and the sums make test
# compares.
all: $(PROGRAM) $(DOSDLL:%=$(O)/%.dll) $(O)/lba0.sums $(DOSDLL:%=$(O)/%.elf)

# The distribution holds the program, the wave drivers, the tree's
# README.md, USAGE.md and licence and AIL/32's. The program comes last,
# its file the folder's.
$(D)/$(notdir $(PROGRAM)): $(PROGRAM) $(DOSDLL:%=$(O)/%.dll) README.md USAGE.md LICENSE lib386/lib_midi/ail32/license
	rm -rf $(D) && mkdir -p $(D)
	cp $(DOSDLL:%=$(O)/%.dll) README.md USAGE.md LICENSE $(D)/
	cp lib386/lib_midi/ail32/license $(D)/LICENSE.ail32
	cp $(PROGRAM) $@

# tools/pack.py writes the folder as an archive whose files take DATE,
# so that the same folder gives the same bytes.
$(ARCHIVE): $(D)/$(notdir $(PROGRAM)) tools/pack.py
	python3 -I tools/pack.py -t $(DATE) $(D) $@

# dist builds the distribution and its archive.
dist: $(D)/$(notdir $(PROGRAM)) $(ARCHIVE)

# Watcom C/C++ 10.0a's qsort, the module of its register-call DOS library
# that LBA.EXE links first, dead code at 0x10010: both builds link it
# first, from the library make fetch takes from 10.0a's CD
$(O)/qsort10.obj: $(W100A_OK) tools/libmod.py
	@mkdir -p $(@D)
	python3 -I tools/libmod.py $(W100A)/WATCOM/LIB386/DOS/CLIB3R.LIB qsort >$@

ifeq ($(CC),openwatcom)
# OpenWatcom links Watcom C 9.01's qsort (sys/qsort.c), in a library of
# its own, in place of its run-time's, and reads ail32.h from a copy less
# its last byte, a Ctrl-Z, which it rejects. It writes a rule for each
# object alone, so that a header renamed stops the build until
# build/dos-386-openwatcom is removed.
WATCOM=$(OW2)
export WATCOM
export PATH:=$(WATCOM)/binl64:$(PATH)
DOS4GW=$(WATCOM)/binw/dos4gw.exe

$(DOSASM:%=$(O)/%.obj): $(O)/%.obj: %.asm $(DOSINC) $(JWASM_OK)
	@mkdir -p $(@D)
	$(DOSAS) $(DOSASFLAGS) -Fo=$@ $<

# cdrom.asm was TASM's: its PUBLIC NoLanguage is -zcw, its frames
# dos/tasm.inc's
$(O)/lib386/lib_cd/cdrom.obj: DOSASFLAGS=-c -q -X -Cx -Zg -W0 -Sa -DNoLanguage=C -zcw -Djumps= -Fidos/tasm.inc $(DOSFIXES:%=-D%)
$(O)/lib386/lib_cd/cdrom.obj: dos/tasm.inc
# AIL/32 as a32wr.mak assembles it
$(O)/lib386/lib_midi/ail32/ail32.obj: DOSASFLAGS=-c -q -X -W0 -Cp -Zd -DDPMI

DOSCFLAGS=-bt=dos -oeaxt -zp2 -4s -zq -s -w0 -x -i=$(WATCOM)/h -i=$(O)/ail32\
	-dWATCOM9 -dCDROM=1 -dDOS -dFIXES -fi=dos/compat.h
DOSLIBS=$(addprefix $(O)/,lib_sys.lib lib_svga.lib lib_3d.lib lib_mix.lib\
	lib_wave.lib lib_midi.lib lib_cd.lib qsort.lib)
$(DOSC:%=$(O)/%.obj) $(DOSQSORT:%=$(O)/%.obj): $(O)/%.obj: %.c dos/compat.h $(OW2_OK)
	@mkdir -p $(@D)
	wcc386 $(DOSCFLAGS) -ad=$(@:.obj=.d) -adt=$@ -add=$< -adfs -fo=$@ $<

# ail32.h as vendored, less the Ctrl-Z that ends it
$(O)/ail32/ail32.h: lib386/lib_midi/ail32/ail32.h
	@mkdir -p $(@D)
	tr -d '\032' <$< >$@
$(O)/lib386/lib_midi/midi.obj $(O)/lib386/lib_sys/adeline.obj: $(O)/ail32/ail32.h

# The libraries, each made by wlib from its members, and each after the
# one before it: two wlibs in one directory clash over their work file.
MKLIB=rm -f $@ && wlib -c -q -b -n $@ $(addprefix +,$^)
$(O)/lib_sys.lib: $(DOSSYS:%=$(O)/%.obj)
	$(MKLIB)
$(O)/lib_svga.lib: $(DOSSVGA:%=$(O)/%.obj) | $(O)/lib_sys.lib
	$(MKLIB)
$(O)/lib_3d.lib: $(DOS3D:%=$(O)/%.obj) | $(O)/lib_svga.lib
	$(MKLIB)
$(O)/lib_mix.lib: $(DOSMIX:%=$(O)/%.obj) | $(O)/lib_3d.lib
	$(MKLIB)
$(O)/lib_wave.lib: $(DOSWAVE:%=$(O)/%.obj) | $(O)/lib_mix.lib
	$(MKLIB)
$(O)/lib_midi.lib: $(DOSMIDI:%=$(O)/%.obj) | $(O)/lib_wave.lib
	$(MKLIB)
$(O)/lib_cd.lib: $(DOSCD:%=$(O)/%.obj) | $(O)/lib_midi.lib
	$(MKLIB)
$(O)/qsort.lib: $(DOSQSORT:%=$(O)/%.obj) | $(O)/lib_cd.lib
	$(MKLIB)

# lba0.map comes with lba0.exe, its statics named
$(PROGRAM): $(O)/qsort10.obj $(DOSGAME:%=$(O)/%.obj) $(DOSLIBS)
	wlink system dos4g name $@ option quiet, caseexact, statics, stack=7000, map=$(O)/lba0.map\
		file { $(O)/qsort10.obj $(DOSGAME:%=$(O)/%.obj) } library { $(DOSLIBS) }

$(DOSDLL:%=$(O)/lib386/lib_samp/%.obj): $(O)/lib386/lib_samp/%.obj: lib386/lib_samp/wave_a.asm lib386/lib_samp/wave.inc $(JWASM_OK)
	@mkdir -p $(@D)
	$(DOSAS) $(DOSASFLAGS) $($*_DEFS) -Fo=$@ $<

$(DOSDLL:%=$(O)/%.dll): $(O)/%.dll: $(O)/lib386/lib_samp/%.obj $(OW2_OK)
	wlink name $@ file $< format os2 lx dll option quiet, map=$(@:.dll=.map)

-include $(wildcard $(O)/*/*.d $(O)/*/*/*.d $(O)/*/*/*/*.d)
else
# MASM 6.11 assembles DOSML and TASM 3.1 DOSTASM from the tree, Watcom C
# 9.01 compiles the C, and 9.5 lib_midi's (DOS95), as their 1994
# makefiles say, the C from a copy of the sources in $(O)/src less the
# push and pop of #pragma pack, which 9.01 rejects (-zp2 lays every
# structure out alike). One DOSBox assembles and compiles every module,
# makes the libraries and links again when any source changes (dos/watcom
# build). The run-time's own qsort is LBA.EXE's.
DOS4GW=$(W901)/WATCOM/BIN/DOS4GW.EXE
DOS95=lib386/lib_midi/midi
DOSDEFS=$(DOSFIXES:%=-d%)
DOSMLDEFS=$(DOSFIXES:%=/D%)
DOSTASMDEFS=$(DOSFIXES:%=/d%)
export DOSGAME DOSSYS DOSSVGA DOS3D DOSMIX DOSWAVE DOSMIDI DOSCD DOSASM DOSML DOSTASM DOS95 DOSDLL
export W901 W95 W100A MASM TASM DOSDEFS DOSMLDEFS DOSTASMDEFS
export $(DOSDLL:%=%_DEFS)
$(O)/src/%: %
	@mkdir -p $(@D)
	LC_ALL=C sed '/^#pragma pack(\(push\|pop\)/d' $< >$@

# lba0.map comes with lba0.exe
$(PROGRAM): $(DOS9SRC:%=$(O)/src/%) $(DOSASM:%=%.asm) $(DOSINC) $(O)/qsort10.obj dos/watcom\
	$(W901_OK) $(W95_OK) $(ML_OK) $(TASM_OK)
	dos/watcom build $(O)

# the wave drivers, assembled by ML 6.11 and linked by 10.0a's wlink, as
# the CD's were, in a DOSBox of their own
$(DOSDLL:%=$(O)/%.dll) &: lib386/lib_samp/wave_a.asm lib386/lib_samp/wave.inc dos/watcom $(W100A_OK) $(ML_OK)
	dos/watcom dll $(O)
endif

$(O)/lba0.sym: $(PROGRAM) tools/wmap2sym.py
	python3 -I tools/wmap2sym.py $(O)/lba0.map $(PROGRAM) >$@

# lba0.fix comes with lba0.elf
$(O)/lba0.elf: $(O)/lba0.sym tools/le2elf.py
	python3 -I tools/le2elf.py -s $(O)/lba0.sym -f $(O)/lba0.fix -o $@ $(PROGRAM)

$(O)/lba0.sums: $(O)/lba0.elf $(DOSDLL:%=$(O)/%.dll) tools/lecmp.py
	cd $(O) && sha256sum $(notdir $(PROGRAM)) $(DOSDLL:%=%.dll) >lba0.sums
	python3 -I tools/lecmp.py -s $(O)/lba0.elf $(O)/lba0.sym >>$@

# each driver's map comes with it
$(DOSDLL:%=$(O)/%.sym): $(O)/%.sym: $(O)/%.dll tools/wmap2sym.py
	python3 -I tools/wmap2sym.py $(O)/$*.map $< >$@

$(DOSDLL:%=$(O)/%.elf): $(O)/%.elf: $(O)/%.sym tools/le2elf.py
	python3 -I tools/le2elf.py -s $< -f $(O)/$*.fix -o $@ $(O)/$*.dll

ifneq ($(DOSFIXES),)
# test, with the fixes: the build's sums, the oracles that need its image
# alone (mk/oracle.mk) and its run to No CD. asmoracle's second run is
# the inputs where LBA.EXE faults, and -f lets waveoracle give a driver
# the calls where the CD's fault.
test: all oracles
	diff dos/$(CC)$(if $(FIXES),-fixes).sums $(O)/lba0.sums
	$(ORACLE)/oracle $(O)/lba0.elf $(O)/lba0.sym
	$(ORACLE)/asmoracle $(O)/lba0.elf $(O)/lba0.sym
	$(ORACLE)/asmoracle $(O)/lba0.elf $(O)/lba0.sym fixes
	$(ORACLE)/waveoracle -f $(O)/w_sb16.elf $(O)/w_sb16.sym
	for d in $(filter-out w_sb16,$(DOSDLL)); do\
		$(ORACLE)/waveoracle -f $(O)/$$d.elf $(O)/$$d.sym cards || exit 1;\
	done
	mkdir -p $(O)/run/cdoracle $(O)/run/fileoracle
	$(ORACLE)/cdoracle -d $(O)/run/cdoracle $(O)/lba0.elf $(O)/lba0.sym
	$(ORACLE)/keyoracle $(O)/lba0.elf $(O)/lba0.sym
	$(ORACLE)/timeoracle $(O)/lba0.elf $(O)/lba0.sym
	$(ORACLE)/vgaoracle $(O)/lba0.elf $(O)/lba0.sym
	$(ORACLE)/fileoracle -d $(O)/run/fileoracle $(O)/lba0.elf $(O)/lba0.sym
	$(ORACLE)/memoracle $(O)/lba0.elf $(O)/lba0.sym
	dos/nodata -g $(DOS4GW) -x $(PROGRAM)

# check, with the fixes: lint and test, then the oracles on the game's
# files, mixoracle and ailoracle, which need the CD's drivers, with them.
check: lint test
	[ -d $(GAMEDIR) ] ||\
		{ echo "make: no $(GAMEDIR): check runs on the game's files" >&2; exit 1; }
	$(ORACLE)/asmoracle -g $(GAMEDIR) $(O)/lba0.elf $(O)/lba0.sym
	$(ORACLE)/waveoracle -f -g $(GAMEDIR) $(O)/w_sb16.elf $(O)/w_sb16.sym
	$(ORACLE)/cdoracle -d $(O)/run/cdoracle $(O)/lba0.elf $(O)/lba0.sym\
		$(LBAISO)/little_big_adventure_1.iso $(LBATMP)/pc $(LBATMP)/pc\
		$(LBATMP)/iso/adeline/ADELINE.CUE $(LBATMP)/pc $(LBATMP)/music/eu\
		$(LBATMP)/gog/lba1/Speedrun/Windows/LBA.DAT - -
	$(ORACLE)/mixoracle $(O)/lba0.elf $(O)/lba0.sym $(GAMEDIR)/M_SB16.DLL
	$(ORACLE)/ailoracle $(O)/lba0.elf $(O)/lba0.sym $(GAMEDIR)
else
# test, LBA.EXE's code: the build's sums, and the oracles whose cases
# hold it as they hold the fixes: the run-time's, waveoracle's own
# scenarios on W_SB16.DLL and the memory's, then its run to No CD.
test: all oracles
	diff dos/$(CC).sums $(O)/lba0.sums
	$(ORACLE)/oracle $(O)/lba0.elf $(O)/lba0.sym
	$(ORACLE)/waveoracle $(O)/w_sb16.elf $(O)/w_sb16.sym
	$(ORACLE)/memoracle $(O)/lba0.elf $(O)/lba0.sym
	dos/nodata -g $(DOS4GW) -x $(PROGRAM)

# check, LBA.EXE's code: lint and test, then the W_SB16.DLL on the
# game's files and the mixer through the CD's M_SB16.DLL.
check: lint test
	[ -d $(GAMEDIR) ] ||\
		{ echo "make: no $(GAMEDIR): check runs on the game's files" >&2; exit 1; }
	$(ORACLE)/waveoracle -g $(GAMEDIR) $(O)/w_sb16.elf $(O)/w_sb16.sym
	$(ORACLE)/mixoracle $(O)/lba0.elf $(O)/lba0.sym $(GAMEDIR)/M_SB16.DLL
endif
