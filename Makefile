
.PHONY: install-python 
install-python: 
	pip install pyinstaller
	pyinstaller -F ./src/fish_viewer/app.py
