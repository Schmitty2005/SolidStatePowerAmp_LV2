# SolidStatePowerAmp LV2 Plugin - Makefile
# Supports native Linux build and Windows cross-compilation via MinGW-w64

PLUGIN_NAME  := solid_state_power_amp
BUNDLE_NAME  := SolidStatePowerAmp.lv2

# Source files
SRCS := src/solid_state_power_amp.c

# LV2 headers (bundled in ./lv2)
INCLUDE := -I.

# ============================================================
#  Linux native build
# ============================================================
CC_LINUX    := gcc
CFLAGS_LINUX := -std=c99 -Wall -Wextra -Wno-unused-parameter \
                -O2 -ffast-math -fPIC $(INCLUDE)
LDFLAGS_LINUX := -shared -lm -Wl,--as-needed

LINUX_SO    := linux_build/$(PLUGIN_NAME).so
LINUX_BUNDLE := linux_build/$(BUNDLE_NAME)

# ============================================================
#  Windows cross-compile (MinGW-w64)
# ============================================================
CC_WIN      := x86_64-w64-mingw32-gcc
CFLAGS_WIN  := -std=c99 -Wall -Wextra -Wno-unused-parameter \
               -O2 -ffast-math $(INCLUDE)
LDFLAGS_WIN := -shared -lm -static-libgcc \
               -Wl,--kill-at

WIN_DLL     := windows_build/$(PLUGIN_NAME).dll
WIN_BUNDLE  := windows_build/$(BUNDLE_NAME)

# ============================================================
#  TTL manifest for Windows uses .dll extension
# ============================================================

.PHONY: all linux windows bundle clean install

all: linux

linux: $(LINUX_BUNDLE)

$(LINUX_SO): $(SRCS)
	@mkdir -p linux_build
	$(CC_LINUX) $(CFLAGS_LINUX) $(LDFLAGS_LINUX) -o $@ $^
	@echo "Built: $@"

$(LINUX_BUNDLE): $(LINUX_SO)
	@mkdir -p $@
	cp $(LINUX_SO) $@/$(PLUGIN_NAME).so
	cp ttl/solid_state_power_amp.ttl $@/
	# Generate manifest.ttl for Linux (.so)
	@printf '@prefix lv2:  <http://lv2plug.in/ns/lv2core#> .\n@prefix rdfs: <http://www.w3.org/2000/01/rdf-schema#> .\n\n<https://github.com/solidstate/SolidStatePowerAmp>\n    a lv2:Plugin ;\n    lv2:binary <$(PLUGIN_NAME).so> ;\n    rdfs:seeAlso <solid_state_power_amp.ttl> .\n' > $@/manifest.ttl
	@echo "Linux LV2 bundle ready: $@"

windows: $(WIN_BUNDLE)

$(WIN_DLL): $(SRCS)
	@mkdir -p windows_build
	$(CC_WIN) $(CFLAGS_WIN) $(LDFLAGS_WIN) -o $@ $^
	@echo "Built: $@"

$(WIN_BUNDLE): $(WIN_DLL)
	@mkdir -p $@
	cp $(WIN_DLL) $@/$(PLUGIN_NAME).dll
	cp ttl/solid_state_power_amp.ttl $@/
	# Generate manifest.ttl for Windows (.dll)
	@printf '@prefix lv2:  <http://lv2plug.in/ns/lv2core#> .\n@prefix rdfs: <http://www.w3.org/2000/01/rdf-schema#> .\n\n<https://github.com/solidstate/SolidStatePowerAmp>\n    a lv2:Plugin ;\n    lv2:binary <$(PLUGIN_NAME).dll> ;\n    rdfs:seeAlso <solid_state_power_amp.ttl> .\n' > $@/manifest.ttl
	@echo "Windows LV2 bundle ready: $@"

# Build both platforms
bundle: linux windows

# Install Linux bundle to system LV2 path
install: $(LINUX_BUNDLE)
	@mkdir -p $(HOME)/.lv2
	cp -r $< $(HOME)/.lv2/$(BUNDLE_NAME)
	@echo "Installed to $(HOME)/.lv2/$(BUNDLE_NAME)"

clean:
	rm -rf linux_build windows_build

# ============================================================
#  Cross-compile check
# ============================================================
check-mingw:
	@which $(CC_WIN) > /dev/null 2>&1 || \
		(echo "MinGW-w64 not found. Install with:" && \
		 echo "  Ubuntu/Debian: sudo apt install gcc-mingw-w64-x86-64" && \
		 echo "  Fedora/RHEL:   sudo dnf install mingw64-gcc" && \
		 exit 1)
	@echo "MinGW-w64 found: $$(which $(CC_WIN))"
