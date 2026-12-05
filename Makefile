.DEFAULT_GOAL := all
PROJECT := vm-manager
VERSION := 0.0.14
SRC_DIR := src
MACHINE_CONFIG := $(SRC_DIR)
BUILD_DIR := build
BIN_DIR := bin
ifeq ($(OS),Windows_NT)
CC := gcc
EXEEXT := .exe
else
$(error vm-manager is intentionally Windows-only)
endif
CPPFLAGS := -I$(MACHINE_CONFIG)
CFLAGS := -std=c11 -Wall -Wextra -O2
LDFLAGS := -mwindows
LDLIBS := -lcomdlg32 -lcomctl32 -luser32 -lgdi32
PREFIX ?= $(USERPROFILE)/.local
BINDIR ?= $(PREFIX)/bin
TARGET := $(BIN_DIR)/vm-manager$(EXEEXT)
OBJECTS := $(BUILD_DIR)/main.o $(BUILD_DIR)/machine_config.o
MKDIR_P = if not exist "$(subst /,\,$1)" mkdir "$(subst /,\,$1)"
RM_RF = if exist "$(subst /,\,$1)" rmdir /S /Q "$(subst /,\,$1)"
COPY_FILE = copy /Y "$(subst /,\,$1)" "$(subst /,\,$2)" >NUL
.PHONY: all clean install info test-config
all: $(TARGET)
$(TARGET): $(OBJECTS)
	@$(call MKDIR_P,$(BIN_DIR))
	$(CC) $(LDFLAGS) $(OBJECTS) $(LDLIBS) -o $@
$(BUILD_DIR)/main.o: $(SRC_DIR)/main.c $(MACHINE_CONFIG)/machine_config.h
	@$(call MKDIR_P,$(BUILD_DIR))
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@
$(BUILD_DIR)/machine_config.o: $(MACHINE_CONFIG)/machine_config.c $(MACHINE_CONFIG)/machine_config.h
	@$(call MKDIR_P,$(BUILD_DIR))
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@
install: $(TARGET)
	@$(call MKDIR_P,$(BINDIR))
	@$(call COPY_FILE,$(TARGET),$(BINDIR)/vm-manager$(EXEEXT))
	@echo Installed vm-manager to $(BINDIR)
clean:
	@$(call RM_RF,$(BUILD_DIR))
	@$(call RM_RF,$(BIN_DIR))
info:
	@echo Project: $(PROJECT)
	@echo Version: $(VERSION)
	@echo Machines: %%USERPROFILE%%\.vmmanager\machines\*.ini

test-config: $(BUILD_DIR)/test-machine-config$(EXEEXT) $(BUILD_DIR)/test-storage-007$(EXEEXT) $(BUILD_DIR)/test-network-008$(EXEEXT) $(BUILD_DIR)/test-hardware-012$(EXEEXT)
	$(BUILD_DIR)/test-machine-config$(EXEEXT)
	$(BUILD_DIR)/test-storage-007$(EXEEXT)
	$(BUILD_DIR)/test-network-008$(EXEEXT)
	$(BUILD_DIR)/test-hardware-012$(EXEEXT)

$(BUILD_DIR)/test-machine-config$(EXEEXT): tests/test_machine_config.c $(MACHINE_CONFIG)/machine_config.c $(MACHINE_CONFIG)/machine_config.h
	@$(call MKDIR_P,$(BUILD_DIR))
	$(CC) $(CPPFLAGS) $(CFLAGS) tests/test_machine_config.c $(MACHINE_CONFIG)/machine_config.c -o $@

$(BUILD_DIR)/test-storage-007$(EXEEXT): tests/test_storage_007.c $(MACHINE_CONFIG)/machine_config.c $(MACHINE_CONFIG)/machine_config.h
	@$(call MKDIR_P,$(BUILD_DIR))
	$(CC) $(CPPFLAGS) $(CFLAGS) tests/test_storage_007.c $(MACHINE_CONFIG)/machine_config.c -o $@

$(BUILD_DIR)/test-network-008$(EXEEXT): tests/test_network_008.c $(MACHINE_CONFIG)/machine_config.c $(MACHINE_CONFIG)/machine_config.h
	@$(call MKDIR_P,$(BUILD_DIR))
	$(CC) $(CPPFLAGS) $(CFLAGS) tests/test_network_008.c $(MACHINE_CONFIG)/machine_config.c -o $@

$(BUILD_DIR)/test-hardware-012$(EXEEXT): tests/test_hardware_012.c $(MACHINE_CONFIG)/machine_config.c $(MACHINE_CONFIG)/machine_config.h
	@$(call MKDIR_P,$(BUILD_DIR))
	$(CC) $(CPPFLAGS) $(CFLAGS) tests/test_hardware_012.c $(MACHINE_CONFIG)/machine_config.c -o $@
