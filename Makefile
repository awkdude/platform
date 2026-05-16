PLATFORM_DIR := ./
DEPS = $(PLATFORM_DIR)/platform.h $(PLATFORM_DIR)util.h
OBJDIR = obj
PLATFORM_SRCS = platform.c util.c
PLATFORM_OBJS := $(patsubst %.c,obj/%.o,$(PLATFORM_SRCS))
ifeq ($(OS),Windows_NT)
	CC = cl
	CXX = cl
	CFLAGS = /Zi /D_DEBUG
	RM = del -Recusre -Force
	SYS_SRCS = impl/impl_win32.cpp
	SYS_OBJS := obj/impl_win32.o
	SYS_LDFLAGS = user32.lib kernel32.lib gdi32.lib libucrt.lib opengl32.lib winmm.lib 
	PLATFORM_LIB = platform.lib
else 
	RM = rm -rf
	CFLAGS = -I$(PLATFORM_DIR) -g -D_DEBUG -DIMPL_GAMEPAD -Wall -Wextra -Wno-multichar -Wno-unused-variable -Wconversion -Wno-unused-parameter -Werror=int-conversion -Werror=sign-compare -fPIC
	LDFLAGS = -lm 
	SYS_SRCS := $(addprefix impl/,impl_linux.c impl_nix.c impl_x11.c impl_alsa.c)
	SYS_LDFLAGS = -lX11 -lXext -lGLX -lXrandr -lasound -lGL -lGLEW 
	PLATFORM_LIB = libplat.so
	SYS_OBJS := $(patsubst impl/%.c,obj/%.o,$(SYS_SRCS)) 
endif
# obj/impl_linux.o obj/impl_nix.o obj/impl_x11.o 
# $(patsubst impl/%.c,obj/%.o,$(SYS_SRCS))
PLATFORM_SRCS += $(SYS_SRCS)
PLATFORM_OBJS += $(SYS_OBJS)

# LDFLAGS += $(LINUX_LDFLAGS)
# OBJS += $(LINUX_OBJS)

all: tags $(PLATFORM_LIB)

ifeq ($(OS),Windows_NT)
$(PLATFORM_LIB): util.h util.c impl/impl_win32.cpp
	cl /c util.c impl/impl_win32.cpp $(CFLAGS)
	lib util.obj impl_win32.obj /out:$@
# link /DLL $(PLATFORM_OBJS) user32.lib xinput.lib /out:platform.dll
#$(PLATFORM_LIB)  
# $(LDFLAGS) /DLL $(SYS_LDFLAGS)

%.o: $(PLATFORM_DIR)/%.c
	$(CC) $(CFLAGS) /c $< /Fo$@

%.o: $(PLATFORM_DIR)/impl/%.c $(DEPS)
	$(CC) $(CFLAGS) /c $< /Fo$@

%.o: $(PLATFORM_DIR)/impl/%.cpp $(DEPS)
	$(CXX) $(CFLAGS) /c $< /Fo$@
clean:
	del /F /Q *.lib *.dll *.obj *.pdb *.ilk *.exe tags obj
else
$(PLATFORM_LIB): $(OBJDIR) $(PLATFORM_OBJS)
	$(CC) -g -shared -o $(PLATFORM_LIB) $(PLATFORM_OBJS) $(LDFLAGS) $(SYS_LDFLAGS)

obj/%.o: $(PLATFORM_DIR)/%.c
	$(CC) $(CFLAGS) -c $< -o $@

obj/%.o: $(PLATFORM_DIR)/impl/%.c $(DEPS)
	$(CC) $(CFLAGS) -c $< -o $@

obj/%.o: $(PLATFORM_DIR)/impl/%.cpp $(DEPS)
	$(CXX) $(CFLAGS) -c $< -o $@
obj:
	mkdir -p obj
clean:
	rm -rf $(OBJDIR) $(PLATFORM_LIB) tags
endif

# $(OBJDIR):
# 	mkdir $(OBJDIR)

fmt:
	@clang-format -i util.h platform.h $(PLATFORM_SRCS)

tags:
	@ctags $(PLATFORM_SRCS)


.PHONY: fmt clean tags dbg
