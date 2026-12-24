LOCAL_PATH := $(call my-dir)

CORE_DIR := $(LOCAL_PATH)/..

SOURCES_C :=

# 7zip
CFLAGS += -DHAVE_7ZIP -D_7ZIP_ST

# CHD
HAVE_CHD = 1

include $(CORE_DIR)/Makefile.common

COREFLAGS := -DANDROID -D__LIBRETRO__ -DUSE_LIBRETRO_VFS $(CFLAGS) $(INCFLAGS) -I$(LOCAL_PATH)/include

# Experimental AArch64 JIT:  ndk-build APP_ABI=arm64-v8a HAVE_JIT=1  (then enable the "puae_jit" option)
# Without HAVE_JIT=1 nothing of the JIT is compiled.
JIT_SOURCES_CXX :=
JIT_CPPFLAGS :=
ifeq ($(HAVE_JIT),1)
ifeq ($(TARGET_ARCH_ABI),arm64-v8a)
COREFLAGS += -DWANT_JIT -I$(RETRODEP)/jit
JIT_SOURCES_CXX := $(EMU)/jit/compemu_support.cpp
JIT_CPPFLAGS := -DUAE
SOURCES_C += $(EMU)/vm.c $(EMU)/jit/compemu.c $(EMU)/jit/compstbl.c
endif
endif

include $(CLEAR_VARS)
LOCAL_MODULE    := retro
LOCAL_SRC_FILES := $(SOURCES_C) $(JIT_SOURCES_CXX)
LOCAL_CFLAGS    := $(COREFLAGS)
LOCAL_CONLYFLAGS := -std=gnu99
LOCAL_CPPFLAGS  := $(JIT_CPPFLAGS)
LOCAL_LDFLAGS   := -Wl,-version-script=$(CORE_DIR)/libretro/link.T
LOCAL_LDLIBS    := -lz -llog
LOCAL_DISABLE_FORMAT_STRING_CHECKS := true
LOCAL_ARM_MODE  := arm
include $(BUILD_SHARED_LIBRARY)
