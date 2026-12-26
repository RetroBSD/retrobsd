CFLAGS := $(ARCHOPTS) -Werror

ifeq ($(ARCH),8086)
	ARCHOPTS := -mtune=8086 -march=i8086
else ifeq($(ARCH),i386)
	ifeq($(UARCH),pentium3)
		UARCHOPTS := -march=pentium3 -mtune=pentium3
		ARCHOPTS := $(UARCHOPTS)
	else
		@echo "no MicroArchitecture specified."
	endif
else ifeq($(ARCH),arm)
	ARCHOPTS := -march=armv7 -mtune=arm700
else
	@echo "cant proceed without target"
endif

# compatible compilers:
# clang (not apple clang)
# gcc
# 9c, 8c

include "arch.mk"
