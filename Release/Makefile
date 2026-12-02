
#################
#################
MAKEFILE       = Makefile
THIS	       = Release
#SHELL         = /bin/tcsh
INCLUDES       = ../includes 
OBJDIR         = "../$(THIS)"
PARSERS        = "../parsers"

ifneq ($(PLATFORM),WIN)
	X11=-lX11
endif

OSTYPE      = `uname -s`
PARSER_TMPS = .sb y.output lex.yy.c sx_y.h sx_y.cpp sx_l.cpp yytopp

#################
#################
# Compiler parameters
#################
#GLIBS     = -lGL -lGLU
GLUTLIB    = -lglut
LIBS      =  -lgomp $(GLIBS) $(X11)
LIBPATH       = .;$(JOGL_LIB)
CLASSPATH    = ".;$(JOGL_LIB)/jogl.jar;$(JOGL_LIB)/gluegen-rt.jar"
INCS  		= -I../jpeglib
# -msse4.1: floor(), ceil() etc. as single instructions (Perlin noise 2.2x
# faster, same results). Needs an SSE4.1 CPU (any x86-64 since ~2008)
OPTLVL     = -O3 -msse4.1

#DEFINES	      = -D$(PLATFORM)  -w -DUSE_GLEE -DUSE_MGR_MATRIX
DEFINES	      = -D$(PLATFORM) $(MAXRGB) -Wall -Wno-non-virtual-dtor -fno-strict-aliasing -fpermissive
#DEFINES	      = -D$(PLATFORM) $(MAXRGB) -Wall -Wno-non-virtual-dtor -fno-strict-aliasing

GLDEFS	      = -fopenmp -DGLEW_STATIC -DGLEW
GFILE         = glew.cpp
LFLAGS        = $(GLDFLAGS)
CFLAGS        = -w $(GCCFLAGS) $(OPTLVL) $(DEFINES) $(GLDEFS) -fopenmp 
#CFLAGS        = -w $(OPTLVL) $(DEFINES) $(GLDEFS)
MFLAGS        = -j6 
CC            = $(shell wx-config --cxx 2>/dev/null || echo g++)
LD	       	  = $(CC)

WXLIBS        = `wx-config --libs  --gl_libs`
WXFLAGS       = `wx-config --cxxflags`

#################
PROGRAM       = vtx.exe
#################
# JAVA 
#################
JFLAGS        = -deprecation
NLIB          = ../jni/$(LIBPRE)vtx$(LIBEXT)
JFILES        = VtxMain.java VtxScene.java
JOBJS         = $(JFILES:.java=.class)
#################
# .SUFFIXES   - implicit dependeny rules
#################
.SUFFIXES:
.SUFFIXES: .java .class
.SUFFIXES: .cpp .o
#################
# Target Rules
#################
build_wx:   parsers wx vtxw
build_jni:  parsers jpeglib jni vtxlib
build_glut: parsers jpeglib glut includes vtxg
build:      build_wx
wx:;	    cd  ../wx; \
            make $(MFLAGS) \
			INCS="-I../includes -I../ -I../Resources/UI" \
			CFLAGS="-w $(GCCFLAGS) -g $(DEFINES) -DNDEBUG \
			$(GLDEFS)"\
			CC="$(CC)" \
			OBJDIR="../$(THIS)" \
			build; \
			cd ../$(THIS); \
			make $(MFLAGS) CFLAGS="$(CFLAGS) -DWXWIN" includes;

jni:;	    @cd ../jni; \
            make \
			CFLAGS="$(CFLAGS) -DJNI $(INCS)" \
			CC="$(CC)" \
			build; \
			cd ../$(THIS); \
			make INCS="-I../jpeglib" includes;

glut:;      @cd  ../glut; \
            make \
			INCS="-I../includes -I../" \
			CFLAGS="$(CFLAGS)" \
			CC="$(CC)" \
			build; \
			cd ../$(THIS); \
			make INCS="-I../jpeglib" includes;

jpeglib:;   @cd  ../jpeglib; \
            make \
			CFLAGS="$(CFLAGS)" \
			CC="$(CC)" \
			OBJDIR="../$(THIS)" \
			LIBS="$(LIBS)" \
			build

parsers:;   @cd  ../parsers; \
            make  \
			CFLAGS="$(CFLAGS) -I../includes -I../" \
			OBJDIR="../$(THIS)" \
			PARSERS="../parsers" \
			INCLUDES="../includes" \
			build	

includes:;	cd  ../includes; \
            make $(MFLAGS) \
			INCS="-I../ -I../includes " \
			CFLAGS="$(CFLAGS)"\
			GFILE="$(GFILE)" \
			CC="$(CC)" \
			OBJDIR="../$(THIS)" \
			LIBS="$(LIBS)" \
			build

vtxlib:;	@echo "### Archiving $(NLIB) ...";
		    $(CC) $(LFLAGS) -shared -o $(NLIB) *.o ../jni/*.o $(LIBS)
			@echo "### done"

vtxg:;	    @echo "### Building vtx-glut ...";
			$(CC) $(CFLAGS) -o $(PROGRAM) *.o ../glut/*.o $(LIBS) $(GLUTLIB);
			@echo "### done"

vtxw:;	    @echo "### Building vtx-wxWidgets ...";
			$(CC) $(CFLAGS) -static -o $(PROGRAM) *.o  `wx-config --libs --gl_libs`;
			@echo "### done"

showenv:;   @echo "CFLAGS = $(CFLAGS)"
			@echo "LFLAGS = $(LFLAGS)"
			@echo "INCS = $(INCS)"
			@echo "PLATFORM = $(PLATFORM)"
			@echo "PATH = $(PATH)"
			@echo "LIBS = `wx-config --libs --gl_libs` $(LIBS)"
			@echo "WXFLAGS = `wx-config --cxxflags`"
			
clean:;		rm -f *.class *.o *.d $(NLIB) $(PROGRAM)  ../jni/*.o ../glut/*.o $(PARSER_TMPS) $(NHDRS)

tarfile:;   tar -cf ../vtx.tar.gz --exclude-vcs --xz  -C ../../ vtx/vtx vtx/Release/vtx.exe vtx/Resources vtx/Saves vtx/Textures vtx/Objects vtx/Shaders
# Windows install bundle: ../dist/VTX-win64-<git describe>.zip
# (only git-tracked, runtime-used files; see ../mkdist.sh -h)
#   make dist                     - build the zip from ../bin/vtx.exe
#   make dist DISTFLAGS="-n -v"   - dry run: list what would be shipped
dist:;		cd .. && ./mkdist.sh $(DISTFLAGS)

undebug:;   rm ../Shaders/*.debug

#################
# Make Utilities
#################
jni_test:;     cd ../jni; java  -Djava.library.path='$(LIBPATH)' -classpath $(CLASSPATH) VtxMain

#test:;         ./vtx.exe --m 
#test:;         ./vtx.exe --m  gasgiant1.spx
test:;         ./vtx.exe --m last.spx

### DEPENDENCIES ###

