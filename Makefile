
.PHONY: install-python 
install-python: 
	uv pip install pyinstaller
	pyinstaller -F ./src/fish_viewer/app.py
