# BM-KC85/4 kernel. Called by scripts/build-kernel.sh (CIRCLEHOME, KC_VERSION, SRC).
VPATH	= $(SRC)
OBJS	= main.o kernel.o storage.o logbuffer.o kccore.o kcmodel3.o kcmodel4.o menu.o keymap.o hdmimode.o scale.o

LIBS	= $(CIRCLEHOME)/addon/fatfs/libfatfs.a \
	  $(CIRCLEHOME)/addon/SDCard/libsdcard.a \
	  $(CIRCLEHOME)/lib/sound/libsound.a \
	  $(CIRCLEHOME)/lib/usb/libusb.a \
	  $(CIRCLEHOME)/lib/input/libinput.a \
	  $(CIRCLEHOME)/lib/fs/libfs.a \
	  $(CIRCLEHOME)/lib/sched/libsched.a \
	  $(CIRCLEHOME)/lib/libcircle.a

include $(CIRCLEHOME)/Rules.mk

INCLUDE	+= -I$(SRC) -I$(SRC)/../third_party/chips -I$(CIRCLEHOME)/addon
CPPFLAGS += -DKC_VERSION=\"$(KC_VERSION)\"
CFLAGS	+= -DKC_VERSION=\"$(KC_VERSION)\"

# the KC85/4 runs tick by tick: the fastest code here
kcmodel3.o kcmodel4.o: OPTIMIZE = -O3

scale.o: OPTIMIZE = -O3

-include $(DEPS)
