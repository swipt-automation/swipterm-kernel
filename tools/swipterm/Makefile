# SPDX-License-Identifier: GPL-2.0-only
SHELL := /bin/bash -eo pipefail

# The kernel Makefile defines its own VERSION.
MAKEOVERRIDES :=

.PHONY: build release upload
.NOTPARALLEL:

build:
	rm -f build/release
	go run .
	tar -czf build/kernel.tar.gz -C build/kernel .
	git rev-parse HEAD > build/release

release: build upload

upload:
	bash upload.sh
