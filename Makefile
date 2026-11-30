# Thin wrapper around CMake. All build settings live in CMakeLists.txt.

RELEASE_DIR := build-release
DEBUG_DIR   := build-debug

.PHONY: all release debug clean distclean

all: release

release:
	cmake -S . -B $(RELEASE_DIR) -DCMAKE_BUILD_TYPE=Release
	cmake --build $(RELEASE_DIR) -j

debug:
	cmake -S . -B $(DEBUG_DIR) -DCMAKE_BUILD_TYPE=Debug
	cmake --build $(DEBUG_DIR) -j

run-debug: debug
	build-debug/checker

run: release
	build-release/checker

# clean up the png generated
clean:
	rm ./imgs/test/*.png

distclean:
	rm -rf build-debug
	rm -rf build-release
