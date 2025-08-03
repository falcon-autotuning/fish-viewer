DIST_DIR = dist/linux-unpacked
FISH_VIEWER_INSTALLATION_DIRECTORY= $(shell pwd)/dist

.PHONY: install-python 
install-python: 
	uv venv .venv
	. .venv/bin/activate && uv pip install . pyinstaller
	. .venv/bin/activate && pyinstaller -F .venv/bin/fish-backend

# Copy preload.js to the output directory
.PHONY: copy_preload
copy_preload:
	cp ./preload.js ./$(DIST_DIR)/preload.js

install-electron:
	yarn add electron --dev 
	yarn add electron-builder --dev

.PHONY: build-electron
build-electron:
	yarn app:dist

.PHONY: build
build: install-python install-electron build-electron copy_preload
	@echo "Build completed successfully."

.PHONY: launch
launch:
	cd $(DIST_DIR); ./fish-backend

.PHONY: create-executable 
create-executable:
	sudo rm -f /usr/bin/fish-viewer; \
	sudo ln -s $(shell pwd)/$(DIST_DIR)/fish-backend /usr/bin/fish-viewer

.PHONY: install
install: create-executable create-wrapper-script create-desktop-file
	@echo "Install completed successfully"

.PHONY: create-wrapper-script
create-wrapper-script:
	echo "#!/bin/bash" > $(DIST_DIR)/launch-fish-viewer.sh; \
	echo "export FISH_VIEWER_INSTALLATION_DIRECTORY=$(FISH_VIEWER_INSTALLATION_DIRECTORY)" >> $(DIST_DIR)/launch-fish-viewer.sh; \
	echo "exec $(CURDIR)/$(DIST_DIR)/fish-backend" >> $(DIST_DIR)/launch-fish-viewer.sh; \
	chmod +x $(DIST_DIR)/launch-fish-viewer.sh

.PHONY: create-desktop-file
create-desktop-file:
	echo "[Desktop Entry]" > $(DIST_DIR)/fish-viewer.desktop; \
	echo "Name=Fish Viewer" >> $(DIST_DIR)/fish-viewer.desktop; \
	echo "Exec=$(CURDIR)/$(DIST_DIR)/launch-fish-viewer.sh" >> $(DIST_DIR)/fish-viewer.desktop; \
	echo "Type=Application" >> $(DIST_DIR)/fish-viewer.desktop; \
	echo "Categories=Utility;" >> $(DIST_DIR)/fish-viewer.desktop; \
	cat $(DIST_DIR)/fish-viewer.desktop; \
	chmod +x $(DIST_DIR)/fish-viewer.desktop; \
	cp $(DIST_DIR)/fish-viewer.desktop ~/.local/share/applications/
