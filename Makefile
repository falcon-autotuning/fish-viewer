
DIST_DIR = dist/linux-unpacked
.PHONY: install-python 
install-python: 
	uv pip install pyinstaller
	pyinstaller -F ./src/fish_viewer/app.py

# Copy preload.js to the output directory
.PHONY: copy_preload
copy_preload:
	cp ./preload.js ./$(DIST_DIR)/preload.js

.PHONY: build-electron
build-electron:
	yarn app:dist

.PHONY: build
build: install-python build-electron copy_preload
	@echo "Build completed successfully."

.PHONY: launch
launch:
	cd $(DIST_DIR); ./fish-viewer

.PHONY: create-executable 
create-executable:
	sudo rm -f /usr/bin/fish; \
	sudo ln -s ./$(DIST_DIR)/fish-viewer /usr/bin/fish

.PHONY: install
install: build create-executable create-desktop-file
	@echo "Install completed successfully"
.PHONY: create-desktop-file
create-desktop-file:
	echo "[Desktop Entry]" > $(DIST_DIR)/fish-viewer.desktop; \
	echo "Name=Fish Viewer" >> $(DIST_DIR)/fish-viewer.desktop; \
	echo "Exec=/usr/bin/fish" >> $(DIST_DIR)/fish-viewer.desktop; \
	echo "Type=Application" >> $(DIST_DIR)/fish-viewer.desktop; \
	echo "Categories=Utility;" >> $(DIST_DIR)/fish-viewer.desktop; \
	chmod +x $(DIST_DIR)/fish-viewer.desktop
