# make                         -> native build, loads EvalFile from the working directory
# make EMBED=1                  -> embed the StockZero NNUE
# make FATHOM=1                 -> Syzygy support
# make pgo                      -> full Profile-Guided Optimization build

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

ifdef FATHOM
CXXFLAGS += -DUSE_FATHOM -Ifathom
OBJ += fathom_tbprobe.o
endif

all: stock

# Compatibility alias: `make engine` also builds the Stock executable.
engine: stock

.PHONY: FORCE
FORCE:

engine.cpp: FORCE
	python src/amalgamate.py

fathom_tbprobe.o: fathom/tbprobe.c
	$(CC) -O3 $(ARCH) -flto -Ifathom -c $< -o $@

stock: $(SRC) $(OBJ)
	$(CXX) $(CXXFLAGS) $(SRC) $(OBJ) -o $@$(EXE) $(LDFLAGS)

pgo:
	$(MAKE) clean
	$(MAKE) engine CXXFLAGS="$(CXXFLAGS) -fprofile-generate" LDFLAGS="$(LDFLAGS) -fprofile-generate"
	./stock$(EXE) bench 13
	rm -f stock$(EXE)
	$(MAKE) engine CXXFLAGS="$(CXXFLAGS) -fprofile-use -fprofile-correction" LDFLAGS="$(LDFLAGS) -fprofile-use"
	rm -f *.gcda

clean:
	rm -f stock stock.exe engine engine.exe *.o *.gcda nnue_blob.cpp embed_nnue embed_nnue.exe
