# SPDX-License-Identifier: GPL-2.0-only
SHELL := /bin/bash -eo pipefail

# The kernel Makefile defines its own VERSION.
MAKEOVERRIDES :=

.PHONY: build release

build:
	go run .
	tar -czf build/kernel.tar.gz -C build/kernel .

release: build
	@version="$$VERSION"; \
	if [ -z "$$version" ]; then \
		base=$$(gmake -s -C ../.. ARCH=swipterm kernelversion); \
		last=$$(git ls-remote --refs origin "refs/tags/$$base-*" | sed -nE 's/^.*-([0-9]+)$$/\1/p' | sort -n | tail -1); \
		version=$$base-$$(( $${last:-0} + 1 )); \
	fi; \
	gh release create "$$version" build/kernel.tar.gz \
		--target "$$(git rev-parse HEAD)" --title "$$version" --notes "kernel $$(git rev-parse --short HEAD)"
