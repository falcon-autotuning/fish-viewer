
.PHONY: install-python 
install-python: 
	uv pip install pyinstaller
	pyinstaller -F ./src/fish_viewer/app.py

.PHONY: build-electron
build-electron:
	yarn app:dist

.PHONY: build
build: install-python build-electron

.PHONY: launch
launch:
	cd dist/linux-unpacked; ./fish-viewer
