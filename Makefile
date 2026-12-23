# ============================================================
# Fish Viewer Build System
# ============================================================

.DEFAULT_GOAL := help

SHELL := /bin/bash

PROJECT_NAME := fish-viewer

ROOT_DIR := $(abspath .)

PRESET ?= linux-clang-release

CMAKE_BUILD_DIR := $(ROOT_DIR)/build/$(PRESET)

BACKEND_NAME := fish-backend
BACKEND_EXECUTABLE := $(CMAKE_BUILD_DIR)/$(BACKEND_NAME)

# ------------------------------------------------------------
# Electron configuration
# ------------------------------------------------------------

DIST_DIR := $(ROOT_DIR)/dist

ELECTRON_DIST_DIR := $(DIST_DIR)/linux-unpacked

ELECTRON_RESOURCES_DIR := $(ROOT_DIR)/build/electron-resources

STAGED_BACKEND := $(ELECTRON_RESOURCES_DIR)/fish-backend

HTML_SOURCE := $(ROOT_DIR)/frontend/index.html

STAGED_HTML := $(ELECTRON_RESOURCES_DIR)/frontend/index.html

# ------------------------------------------------------------
# Installation configuration
# ------------------------------------------------------------

INSTALL_PREFIX ?= $(HOME)/.local

INSTALL_DIR := $(INSTALL_PREFIX)/opt/$(PROJECT_NAME)

BIN_DIR := $(INSTALL_PREFIX)/bin

APPLICATIONS_DIR := $(HOME)/.local/share/applications

DESKTOP_FILE := $(APPLICATIONS_DIR)/$(PROJECT_NAME).desktop

# ------------------------------------------------------------
# Native library packaging
# ------------------------------------------------------------

VCPKG_TRIPLET ?= x64-linux-dynamic

VCPKG_LIB_DIR := \
	$(ROOT_DIR)/vcpkg_installed/$(VCPKG_TRIPLET)/lib

STAGED_LIB_DIR := $(ELECTRON_RESOURCES_DIR)/lib

PATCHELF ?= patchelf

APPIMAGE_PATTERN := $(DIST_DIR)/*.AppImage

# ------------------------------------------------------------
# Test configuration
# ------------------------------------------------------------

CTEST_ARGS ?= --output-on-failure

# ------------------------------------------------------------
# Phony targets
# ------------------------------------------------------------

.PHONY: \
	help presets \
	vcpkg-bootstrap configure build rebuild \
	test test-list test-filter \
	electron-deps electron-dev electron-build \
	stage-backend stage-html stage-resources \
	package install uninstall launch \
	clean clean-electron clean-all \
	stage-libs \
	patch-backend \
	stage-resources \
	appimage

# ============================================================
# Help
# ============================================================

##@ General

help: ## Display this help message
	@awk 'BEGIN {FS = ":.*##"; \
		printf "\n\033[1;36mFish Viewer Build System\033[0m\n\n"; \
	} \
	/^##@/ { \
		printf "\n\033[1;33m%s\033[0m\n", substr($$0, 5); \
		next; \
	} \
	/^[a-zA-Z0-9_.-]+:.*##/ { \
		printf "  \033[36m%-24s\033[0m %s\n", $$1, $$2; \
	}' $(MAKEFILE_LIST)
	@printf "\n"
	@printf "Current preset: \033[1m%s\033[0m\n" "$(PRESET)"
	@printf "\n"
	@printf "Examples:\n"
	@printf "  make build PRESET=linux-clang-debug\n"
	@printf "  make test PRESET=linux-clang-debug\n"
	@printf "  make test-filter FILTER='VoltageStatesIntegrationTests.*'\n"
	@printf "  make package PRESET=linux-clang-release\n"
	@printf "  make install\n\n"

presets: ## List available CMake presets
	@cmake --list-presets=all

##@ C++ Backend

vcpkg-bootstrap: ## Bootstrap vcpkg dependencies
	@echo "[vcpkg] Bootstrapping..."
	@cmake -P cmake/bootstrap/bootstrap-vcpkg.cmake

configure: vcpkg-bootstrap ## Configure the selected CMake preset
	@echo "[cmake] Configuring $(PRESET)..."
	@cmake --preset $(PRESET)

build: configure ## Build the C++ backend
	@echo "[cmake] Building $(PRESET)..."
	@cmake --build --preset $(PRESET)

rebuild: clean build ## Clean and rebuild the C++ backend

##@ Testing

test: build ## Run all backend GoogleTests through CTest
	@echo "[test] Running backend tests..."
	@ctest --test-dir "$(CMAKE_BUILD_DIR)" $(CTEST_ARGS)

test-list: build ## List discovered GoogleTests
	@ctest --test-dir "$(CMAKE_BUILD_DIR)" -N

test-filter: build ## Run GoogleTests matching FILTER=<pattern>
	@if [ -z "$(FILTER)" ]; then \
		echo "Usage: make test-filter FILTER='VoltageStatesIntegrationTests.*'"; \
		exit 1; \
	fi
	@"$(CMAKE_BUILD_DIR)/tests/fish-viewer-tests" \
		--gtest_filter="$(FILTER)"

##@ Electron Development

electron-deps: ## Install Electron dependencies
	@yarn install --frozen-lockfile

electron-dev: stage-backend stage-html electron-deps ## Launch Electron
	@FISH_VIEWER_INSTALLATION_DIRECTORY="$(ELECTRON_RESOURCES_DIR)" \
		yarn start

##@ Packaging

stage-libs: stage-backend ## Stage required vcpkg shared libraries
	@echo "[package] Staging native libraries..."
	@bash scripts/stage-linux-libs.sh \
		"$(STAGED_BACKEND)" \
		"$(VCPKG_LIB_DIR)" \
		"$(STAGED_LIB_DIR)"

patch-backend: stage-libs ## Configure backend library search path
	@echo "[package] Configuring backend RPATH..."
	@command -v "$(PATCHELF)" >/dev/null || \
		(echo "patchelf is required for AppImage packaging" && exit 1)
	@$(PATCHELF) \
		--set-rpath '$$ORIGIN/lib' \
		"$(STAGED_BACKEND)"

stage-resources: patch-backend stage-html ## Stage all Electron resources
	@echo "[package] Native resources ready."

stage-html: ## Stage HTML frontend for Crow
	@mkdir -p "$(ELECTRON_RESOURCES_DIR)/frontend"
	@cp "$(HTML_SOURCE)" "$(STAGED_HTML)"

stage-backend: build ## Stage C++ backend for Electron Builder
	@mkdir -p "$(ELECTRON_RESOURCES_DIR)"
	@cp "$(BACKEND_EXECUTABLE)" "$(STAGED_BACKEND)"
	@chmod +x "$(STAGED_BACKEND)"

electron-build: electron-deps stage-resources ## Package Electron application
	@yarn app:dist

package: electron-build ## Build complete Fish Viewer application
	@echo "[package] Application available at $(ELECTRON_DIST_DIR)"

appimage: test stage-resources electron-deps ## Build a tested Linux AppImage
	@echo "[appimage] Building Fish Viewer AppImage..."
	@yarn app:dist --linux AppImage
	@echo ""
	@echo "[appimage] Generated artifacts:"
	@ls -lh $(APPIMAGE_PATTERN)

##@ Installation

install: package ## Install Fish Viewer for the current user
	@echo "[install] Installing Fish Viewer..."
	@mkdir -p "$(INSTALL_DIR)"
	@mkdir -p "$(BIN_DIR)"
	@mkdir -p "$(APPLICATIONS_DIR)"
	@cp -a "$(ELECTRON_DIST_DIR)/." "$(INSTALL_DIR)/"
	@printf '%s\n' \
		'#!/usr/bin/env bash' \
		'exec "$(INSTALL_DIR)/$(PROJECT_NAME)" "$$@"' \
		> "$(INSTALL_DIR)/launch-fish-viewer.sh"
	@chmod +x "$(INSTALL_DIR)/launch-fish-viewer.sh"
	@ln -sfn \
		"$(INSTALL_DIR)/launch-fish-viewer.sh" \
		"$(BIN_DIR)/$(PROJECT_NAME)"
	@printf '%s\n' \
		'[Desktop Entry]' \
		'Type=Application' \
		'Name=Fish Viewer' \
		'Comment=Falcon HDF5 Measurement Viewer' \
		'Exec=$(INSTALL_DIR)/launch-fish-viewer.sh' \
		'Terminal=false' \
		'Categories=Science;Education;' \
		> "$(DESKTOP_FILE)"
	@echo "[install] Installation complete."
	@echo "  Command: $(BIN_DIR)/$(PROJECT_NAME)"

launch: ## Launch the installed desktop application
	@test -x "$(INSTALL_DIR)/launch-fish-viewer.sh" || \
		(echo "Fish Viewer is not installed. Run make install." && exit 1)
	@"$(INSTALL_DIR)/launch-fish-viewer.sh"

uninstall: ## Remove the installed desktop application
	@echo "[uninstall] Removing Fish Viewer..."
	@rm -f "$(BIN_DIR)/$(PROJECT_NAME)"
	@rm -f "$(DESKTOP_FILE)"
	@rm -rf "$(INSTALL_DIR)"
	@echo "[uninstall] Complete."

##@ Maintenance

clean: ## Remove CMake build artifacts
	@rm -rf "$(ROOT_DIR)/build"
	@echo "[clean] CMake artifacts removed."

clean-electron: ## Remove Electron packaging artifacts
	@rm -rf "$(DIST_DIR)"
	@echo "[clean] Electron artifacts removed."

clean-all: clean clean-electron ## Remove all build artifacts and vcpkg installations
	@rm -rf "$(ROOT_DIR)/vcpkg_installed"
	@echo "[clean] Complete."
