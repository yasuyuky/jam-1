PYTHON ?= python3

.PHONY: firmware
firmware:
	$(PYTHON) tools/build_fm1.py firmware
