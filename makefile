# Makefile per ConnKeeper

SRC_DIR = src
OBJ_DIR = obj
BIN_DIR = bin
RES_DIR = res
CFG_DIR = cfg

TARGET = $(BIN_DIR)/ConnKeeper.exe
SRC = $(SRC_DIR)/connkeeper.cpp
RES = $(RES_DIR)/connkeeper.rc
RESOBJ = $(OBJ_DIR)/connkeeper_res.o

CXX = g++
CXXFLG =-std=c++17 -Wall -Wpedantic -Wl,-subsystem,windows -s -fno-exceptions -fno-rtti
LIBS =-luser32 -lgdi32 -lkernel32 -lshell32 -lcomctl32 -lwininet
RC = windres
RCFLG = -Isrc -O coff

# Regole

all: $(TARGET)

$(RESOBJ): $(RES)
	@mkdir -p $(OBJ_DIR)
	$(RC) $(RCFLG) $< -o $@

$(TARGET): $(SRC) $(RESOBJ)
	@mkdir -p $(BIN_DIR)
	$(CXX) $(CXXFLG) $^ $(LIBS) -o $@
	@cp -rf $(CFG_DIR)/* $(BIN_DIR)/ 2>/dev/null || true

clean:
	rm -f $(OBJ_DIR)/* $(BIN_DIR)/*
#   rm -rf $(OBJ_DIR) $(BIN_DIR)

.PHONY: all clean