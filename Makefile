# tcamake Makefile
NEED_SOCKET = 1
NEED_PTHREADS = 1
NEED_TCANETPP = 1
NEED_OPENSSL = 1

ifdef TCAMAKE_DEBUG
OPT_FLAGS = -g
endif

CXXFLAGS=   -std=c++23
LIBS =      -lrt
INCLUDES =  -Iinclude

BIN =  	    volgen
OBJS =      src/VolGen.o src/volgen_main.o

TEST_BIN =  test/volgen_test
TEST_OBJS = src/VolGen.o test/volgen_test.o

ALL_OBJS =  $(OBJS) test/volgen_test.o
ALL_BINS =  $(BIN) $(TEST_BIN)

# -------------------------

ifeq ($(TCAMAKE_HOME),)
	TCAMAKE_HOME := $(shell realpath ../tcamake)
endif

include $(TCAMAKE_HOME)/tcamake_include

# -------------------------

all: volgen

volgen: $(OBJS)
	$(make-cxxbin-rule)

$(TEST_BIN): $(TEST_OBJS)
	$(make-cxxbin-rule)

test: volgen $(TEST_BIN)
	./$(TEST_BIN)
	bash test/run_cli_tests.sh

clean:
	$(RM) $(OBJS) test/volgen_test.o \
	*.d *.D *.bd src/*d src/*.D src/*.bd test/*.d test/*.D test/*.bd

distclean: clean
	$(RM) $(BIN) $(TEST_BIN)

install:
ifdef TCAMAKE_PREFIX
	( cp volgen $(TCAMAKE_PREFIX)/bin/ )
	( cp bin/mkiso.sh $(TCAMAKE_PREFIX)/bin )
	( cp bin/voldiff.sh $(TCAMAKE_PREFIX)/bin )
endif
