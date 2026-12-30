LIBC_DIR := $(patsubst %/,%,$(dir $(abspath $(lastword $(MAKEFILE_LIST)))))
VERSION := $(shell cat $(LIBC_DIR)/VERSION)
SOMAJOR := $(firstword $(subst ., ,$(VERSION)))

CROSS ?= $(if $(shell command -v x86_64-elf-gcc 2>/dev/null),x86_64-elf-,)
CC := $(CROSS)gcc
AR := $(CROSS)ar
LD := $(CROSS)ld
BIN_DIR ?= $(LIBC_DIR)/build

ifeq ($(CROSS),)
HOST_FIX := -fno-stack-clash-protection -fcf-protection=none -U_FORTIFY_SOURCE \
	-nostdinc -isystem $(shell $(CC) -print-file-name=include) -D_LIBC_LIMITS_H_
HOST_NOPIE := -fno-pie
endif

CPPFLAGS :=
DEPFLAGS := -MMD -MP
# fp-contract=off: компилятор не имеет права склеивать a*b+c в FMA,
# иначе безошибочные трюки libm (Деккер, two_sum) ломаются.
ARCH_FLAGS := -m64 -mno-red-zone -mcmodel=small -ffp-contract=off -fno-math-errno
USER_CFLAGS := -g -O1 -ffreestanding -fno-stack-protector -fno-pic $(HOST_NOPIE) $(ARCH_FLAGS) $(HOST_FIX)
USER_SO_CFLAGS := -g -O2 -ffreestanding -fno-stack-protector -fPIC -fno-plt $(ARCH_FLAGS) $(HOST_FIX)
LD_STUB_CFLAGS := -g -O2 -ffreestanding -fno-builtin -fno-stack-protector -fPIE \
	-fvisibility=hidden -fno-plt -fno-tree-loop-distribute-patterns -Wa,--noexecstack $(ARCH_FLAGS) $(HOST_FIX)
SHLIB_LDFLAGS := -shared --hash-style=sysv -z noexecstack
INTERP_LINK_FLAGS := -shared -Bsymbolic --hash-style=sysv -z noexecstack -z now -z noseparate-code \
	-z max-page-size=4096 -z common-page-size=4096 -e _pc_interp_entry -soname ld-purec.so.1

OBJ_DIR := $(BIN_DIR)/obj/libc
LIB_DIR := $(BIN_DIR)/lib
OBJECTS := $(addprefix $(OBJ_DIR)/,runtime.o stdlib.o string.o ctype.o stdio.o scanf.o unistd.o time.o \
	setjmp.o dlfcn.o signal.o locale.o process.o posix.o tty.o socket.o syslog.o event.o posix_extra.o \
	compat.o getopt.o fnmatch.o regex.o iconv.o malloc.o pthread.o wchar.o fpconv.o search.o)
SO_OBJ_DIR := $(OBJ_DIR)/pic
SO_OBJECTS := $(OBJECTS:$(OBJ_DIR)/%.o=$(SO_OBJ_DIR)/%.o)
TARGET := $(LIB_DIR)/libpurec.a
SO_REAL := $(LIB_DIR)/libpurec.so.$(VERSION)
SO_SONAME := libpurec.so.$(SOMAJOR)
SO_SONAME_LINK := $(LIB_DIR)/$(SO_SONAME)
SO_TARGET := $(LIB_DIR)/libpurec.so
SO_LD_SCRIPT := $(LIBC_DIR)/userspace-so.ld
CRT0 := $(LIB_DIR)/crt0.o
CRT0_PIC := $(LIB_DIR)/crt0-pic.o

LIBM_OBJECTS := $(patsubst $(LIBC_DIR)/%.c,$(OBJ_DIR)/%.o,$(wildcard $(LIBC_DIR)/libm/*.c))
LIBM_SO_OBJECTS := $(LIBM_OBJECTS:$(OBJ_DIR)/%.o=$(SO_OBJ_DIR)/%.o)
LIBM_A := $(LIB_DIR)/libm.a
LIBM_SONAME := libm.so.6
LIBM_SO_REAL := $(LIB_DIR)/$(LIBM_SONAME)
LIBM_SO := $(LIB_DIR)/libm.so

LD_OBJ_DIR := $(OBJ_DIR)/ld
LD_STUB := $(LIB_DIR)/pc-ld.o
LD_STUB_OBJECTS := $(LD_OBJ_DIR)/ld.o $(LD_OBJ_DIR)/ld_entry.o $(LD_OBJ_DIR)/ld_tls.o
LD_INTERP := $(LIB_DIR)/ld-purec.so.1
LD_INTERP_OBJECTS := $(LD_OBJ_DIR)/ld_interp.o $(LD_OBJ_DIR)/ld_interp_entry.o $(LD_OBJ_DIR)/ld_tls.o

COMPAT_LIBS := $(addprefix $(LIB_DIR)/lib,$(addsuffix .a,pthread dl rt util))

.PHONY: all test clean version
all: $(TARGET) $(SO_TARGET) $(LIBM_A) $(LIBM_SO) $(CRT0) $(CRT0_PIC) $(LD_STUB) $(LD_INTERP) $(COMPAT_LIBS)

version:
	@echo $(VERSION)

-include $(OBJECTS:.o=.d) $(SO_OBJECTS:.o=.d) $(LIBM_OBJECTS:.o=.d) $(LIBM_SO_OBJECTS:.o=.d)
-include $(LD_STUB_OBJECTS:.o=.d) $(LD_INTERP_OBJECTS:.o=.d)

$(COMPAT_LIBS):
	@mkdir -p $(@D)
	rm -f $@
	$(AR) rcs $@

$(TARGET): $(OBJECTS)
	@mkdir -p $(@D)
	rm -f $@
	$(AR) rcs $@ $^

$(SO_REAL): $(SO_OBJECTS) $(SO_LD_SCRIPT) $(LIBC_DIR)/Makefile $(LIBC_DIR)/VERSION
	@mkdir -p $(@D)
	$(LD) $(SHLIB_LDFLAGS) -soname $(SO_SONAME) -T $(SO_LD_SCRIPT) -o $@ $(SO_OBJECTS)

$(SO_SONAME_LINK): $(SO_REAL)
	ln -sf $(notdir $<) $@

$(SO_TARGET): $(SO_SONAME_LINK)
	ln -sf $(SO_SONAME) $@

$(LIBM_A): $(LIBM_OBJECTS)
	@mkdir -p $(@D)
	rm -f $@
	$(AR) rcs $@ $^

$(LIBM_SO_REAL): $(LIBM_SO_OBJECTS) $(SO_LD_SCRIPT) $(SO_TARGET)
	@mkdir -p $(@D)
	$(LD) $(SHLIB_LDFLAGS) -soname $(LIBM_SONAME) -T $(SO_LD_SCRIPT) -o $@ $(LIBM_SO_OBJECTS) -L$(LIB_DIR) -lpurec

$(LIBM_SO): $(LIBM_SO_REAL)
	ln -sf $(LIBM_SONAME) $@

$(CRT0): $(LIBC_DIR)/crt0.c
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(DEPFLAGS) $(USER_CFLAGS) -c $< -o $@

$(CRT0_PIC): $(LIBC_DIR)/crt0.c
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(DEPFLAGS) $(USER_SO_CFLAGS) -c $< -o $@

$(OBJ_DIR)/%.o: $(LIBC_DIR)/%.c
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(DEPFLAGS) $(USER_CFLAGS) -c $< -o $@

$(OBJ_DIR)/%.o: $(LIBC_DIR)/%.S
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(DEPFLAGS) $(USER_CFLAGS) -c $< -o $@

$(SO_OBJ_DIR)/%.o: $(LIBC_DIR)/%.c
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(DEPFLAGS) $(USER_SO_CFLAGS) -c $< -o $@

$(SO_OBJ_DIR)/%.o: $(LIBC_DIR)/%.S
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(DEPFLAGS) $(USER_SO_CFLAGS) -c $< -o $@

$(LD_STUB): $(LD_STUB_OBJECTS)
	@mkdir -p $(@D)
	$(LD) -r -o $@ $^

$(LD_INTERP): $(LD_INTERP_OBJECTS)
	@mkdir -p $(@D)
	$(LD) $(INTERP_LINK_FLAGS) -o $@ $^

$(LD_OBJ_DIR)/ld_interp.o: $(LIBC_DIR)/ld/ld.c

$(LD_OBJ_DIR)/%.o: $(LIBC_DIR)/ld/%.c
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(DEPFLAGS) $(LD_STUB_CFLAGS) -c $< -o $@

$(LD_OBJ_DIR)/%.o: $(LIBC_DIR)/ld/%.S
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(DEPFLAGS) $(LD_STUB_CFLAGS) -c $< -o $@

test:
	$(MAKE) -C $(LIBC_DIR)/tests test

clean:
	rm -rf $(LIBC_DIR)/build
