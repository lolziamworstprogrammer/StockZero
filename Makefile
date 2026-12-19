# make                         -> native build, loads EvalFile from the working directory
# make EMBED=1                  -> embed the StockZero NNUE
# make EMBED_L=1 USE_LEELA=1    -> embed LEELA_NET (default model.onnx) into the executable
# make EMBED=1 EMBED_L=1 USE_LEELA=1 -> embed both networks
# make FATHOM=1                 -> Syzygy support
# make pgo                      -> full Profile-Guided Optimization build
# make android                  -> build a native Android/Termux executable (run inside Termux)

CXX      ?= g++
CC       ?= gcc
.DEFAULT_GOAL := all
ARCH     ?= -march=native
CXXFLAGS ?= -O3 -std=c++17 -pthread -DNDEBUG -flto -fno-exceptions -fno-rtti
CXXFLAGS += $(ARCH)
LDFLAGS  ?= -static -flto

SRC       = engine.cpp
ifeq ($(OS),Windows_NT)
EXE := .exe
endif

NET ?= nn-baff1ede1f90.nnue
ifdef EMBED
CXXFLAGS += -DEMBED_NNUE
OBJ += nnue_blob.o
embed_nnue$(EXE): embed_nnue.cpp
	$(CXX) -O2 -std=c++17 embed_nnue.cpp -o embed_nnue$(EXE)
nnue_blob.cpp: $(NET) embed_nnue$(EXE)
	./embed_nnue$(EXE) $(NET) nnue_blob.cpp
nnue_blob.o: nnue_blob.cpp
	$(CXX) -O1 -std=c++17 -c nnue_blob.cpp -o nnue_blob.o
endif

ifeq ($(USE_LEELA),1)
CXXFLAGS += -DUSE_LEELA -fexceptions -frtti $(shell pkg-config --cflags opencv5)
LEELA_LIBS := $(shell pkg-config --libs opencv5) -lz
LDFLAGS := -flto $(LEELA_LIBS)
endif

ifeq ($(EMBED_L),1)
ifneq ($(USE_LEELA),1)
$(error EMBED_L=1 requires USE_LEELA=1)
endif
LEELA_NET ?= model.onnx
CXXFLAGS += -DEMBED_LEELA
OBJ += leela_blob.o
leela_blob.cpp: $(LEELA_NET) src/embed_leela.py
	python src/embed_leela.py "$(LEELA_NET)" leela_blob.cpp
leela_blob.o: leela_blob.cpp
	$(CXX) -O1 -std=c++17 -c leela_blob.cpp -o leela_blob.o
endif

ifdef FATHOM
CXXFLAGS += -DUSE_FATHOM -Ifathom
OBJ += fathom_tbprobe.o
endif

all: engine

.PHONY: FORCE android
FORCE:

engine.cpp: FORCE
	python src/amalgamate.py

fathom_tbprobe.o: fathom/tbprobe.c
	$(CC) -O3 $(ARCH) -flto -Ifathom -c $< -o $@

engine: $(SRC) $(OBJ)
	$(CXX) $(CXXFLAGS) $(SRC) $(OBJ) -o $@$(EXE) $(LDFLAGS)

# This target is intended to be run inside Termux on the Android device.
# Termux's clang toolchain already targets the device's Android ABI.
# It produces a Termux executable, not an APK or an Android JNI library.
android:
	$(MAKE) clean
	$(MAKE) engine CXX=clang++ CC=clang ARCH=-march=armv8-a LDFLAGS=-flto

pgo:
	$(MAKE) clean
	$(MAKE) engine CXXFLAGS="$(CXXFLAGS) -fprofile-generate" LDFLAGS="$(LDFLAGS) -fprofile-generate"
	./engine$(EXE) bench 13
	rm -f engine$(EXE)
	$(MAKE) engine CXXFLAGS="$(CXXFLAGS) -fprofile-use -fprofile-correction" LDFLAGS="$(LDFLAGS) -fprofile-use"
	rm -f *.gcda

clean:
	rm -f engine engine.exe *.o *.gcda nnue_blob.cpp leela_blob.cpp embed_nnue embed_nnue.exe
