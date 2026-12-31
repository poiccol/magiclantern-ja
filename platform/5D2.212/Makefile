MODEL = 5D2
FW_VERSION = 212

TOP_DIR = ../..

AUTOEXEC_BASE = 0x800000
FIR_BASE = 0x800120

FIRMWARE_ID	= 0x80000218

MAIN_FIRMWARE_ADDR = 0xFF810000
PLATFORM_ARCH = armv5te
ML_BOOT_OBJ = boot-d45.o

# DryOSmemory map
# RESTARTSTART is selected to be just above the end of the bss
#
RESTARTSTART = 0x4E000

ML_SRC_EXTRA_OBJS = $(BUILD_DIR)/afma.o $(BUILD_DIR)/asm.o $(BUILD_DIR)/bfnt_test.o \
                    $(BUILD_DIR)/ja_test.o

include ../Makefile
.DEFAULT_GOAL := $(BUILD_DIR)/cam_complete

# 日本語フォント (OFL 1.1) とライセンス文・バイナリ辞書。作り方は tools/ja/make_font.py, make_dict.py
zip_contents:: $(ZIP_DIR) | $(BUILD_DIR)
	$(CP) $(TOP_DIR)/data/fonts/mplus23.mjf $(TOP_DIR)/data/fonts/mplus32.mjf \
	      $(TOP_DIR)/data/fonts/MPLUSOFL.TXT $(ZIP_DIR)/ML/fonts/
	$(CP) $(TOP_DIR)/data/lang/ja.mjl $(ZIP_DIR)/ML/lang/
