.DEFAULT_GOAL := all

CM_GENERATED_MAKEFILE := Makefile

.PHONY: all dq-comp autotest test test-windows check comptest cleantest

all:
	@$(MAKE) --no-print-directory -f $(CM_GENERATED_MAKEFILE) all

dq-comp:
	@if [ ! -f "$(CM_GENERATED_MAKEFILE)" ]; then cmake -S . -B .; fi
	@$(MAKE) --no-print-directory -f $(CM_GENERATED_MAKEFILE) dq-comp

autotest:
	@$(MAKE) --no-print-directory -f $(CM_GENERATED_MAKEFILE) autotest/fast

test:
	@$(MAKE) --no-print-directory -f $(CM_GENERATED_MAKEFILE) test/fast

test-windows: all
	@$(MAKE) --no-print-directory -f $(CM_GENERATED_MAKEFILE) test-windows/fast

check:
	@$(MAKE) --no-print-directory -f $(CM_GENERATED_MAKEFILE) check/fast

comptest:
	@$(MAKE) --no-print-directory -f $(CM_GENERATED_MAKEFILE) comptest/fast

cleantest:
	@$(MAKE) --no-print-directory -f $(CM_GENERATED_MAKEFILE) cleantest/fast

.PHONY: cross-aarch64-linux cross-armhf-linux cross-rv64g-linux cross-x86_64-win package-x86_64-linux package-x86_64-linux-full package-x86_64-linux-full-release package-linux-release package-linux-full-release package-x86_64-win package-windows-release package-win-release
.PHONY: package-arm64-linux package-aarch64-linux

cross-aarch64-linux: dq-comp
	cmake -S . -B build-cross/aarch64-linux -DCMAKE_TOOLCHAIN_FILE=toolchains/aarch64-linux.cmake $(CMAKE_EXTRA_ARGS)
	$(MAKE) -j"$$(nproc)" -C build-cross/aarch64-linux

cross-armhf-linux: dq-comp
	cmake -S . -B build-cross/armhf-linux -DCMAKE_TOOLCHAIN_FILE=toolchains/armhf-linux.cmake $(CMAKE_EXTRA_ARGS)
	$(MAKE) -j"$$(nproc)" -C build-cross/armhf-linux

cross-rv64g-linux: dq-comp
	cmake -S . -B build-cross/rv64g-linux -DCMAKE_TOOLCHAIN_FILE=toolchains/rv64g-linux.cmake $(CMAKE_EXTRA_ARGS)
	$(MAKE) -j"$$(nproc)" -C build-cross/rv64g-linux

cross-x86_64-win: dq-comp
	cmake -S . -B build-cross/x86_64-win -DCMAKE_TOOLCHAIN_FILE=toolchains/x86_64-win.cmake $(CMAKE_EXTRA_ARGS)
	$(MAKE) -j"$$(nproc)" -C build-cross/x86_64-win

package-x86_64-linux: all
	tools/package-linux-release.sh

package-arm64-linux: cross-aarch64-linux
	BUILD_DIR="$(CURDIR)/build-cross/aarch64-linux/bin" \
	  DQ_LINUX_PACKAGE_ARCH=arm64 DQ_LINUX_PACKAGE_FULL=0 \
	  tools/package-linux-release.sh

package-aarch64-linux: package-arm64-linux

package-x86_64-linux-full: all
	DQ_LINUX_PACKAGE_FULL=1 \
	  PACKAGE_NAME="dq-$$(sed -n 's/^#define DQ_COMPILER_VERSION[[:space:]]*"\([^"]*\)".*/\1/p' compiler/src/version.h)-x86_64-linux-full" \
	  tools/package-linux-release.sh

package-x86_64-linux-full-release: package-x86_64-linux-full

package-linux-release: package-x86_64-linux

package-linux-full-release: package-x86_64-linux-full

package-x86_64-win: cross-x86_64-win
	tools/package-windows-release.sh

package-windows-release: package-x86_64-win

package-win-release: package-x86_64-win

%:
	@$(MAKE) --no-print-directory -f $(CM_GENERATED_MAKEFILE) $@
