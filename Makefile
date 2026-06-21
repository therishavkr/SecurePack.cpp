CXX      := g++
CXXFLAGS := -std=c++17 -Wall -Wextra -O2

# Source files
SRC_BITIO   := src/bitio.cpp
SRC_HUFFMAN := src/huffman.cpp
SRC_ARCHIVE := src/archive.cpp
SRC_CRYPTO  := src/crypto.cpp

# OpenSSL — adjust paths for your platform.
# Ubuntu/Debian (including WSL):  sudo apt install libssl-dev
# macOS:                          brew install openssl
# Windows (MSYS2):                pacman -S mingw-w64-ucrt-x86_64-openssl
SSL_LFLAGS := -lssl -lcrypto

.PHONY: all test_bitio test_huffman test_crc32 test_archive clean

all: hpack

# ── Stage 1 ────────────────────────────────────────────────────────────────
test_bitio: tests/test_bitio.cpp $(SRC_BITIO)
	$(CXX) $(CXXFLAGS) -o $@ $^
	./$@

# ── Stage 2 ────────────────────────────────────────────────────────────────
test_huffman: tests/test_huffman.cpp $(SRC_HUFFMAN) $(SRC_BITIO)
	$(CXX) $(CXXFLAGS) -o $@ $^
	./$@

# ── Stage 3 ────────────────────────────────────────────────────────────────
test_crc32: tests/test_crc32.cpp
	$(CXX) $(CXXFLAGS) -o $@ $^
	./$@

# ── Stage 4 + 5 ────────────────────────────────────────────────────────────
test_archive: tests/test_archive.cpp $(SRC_ARCHIVE) $(SRC_HUFFMAN) $(SRC_BITIO)
	$(CXX) $(CXXFLAGS) -o $@ $^
	./$@

# ── Final binary ────────────────────────────────────────────────────────────
hpack: src/main.cpp $(SRC_ARCHIVE) $(SRC_HUFFMAN) $(SRC_BITIO) $(SRC_CRYPTO)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(SSL_LFLAGS)

clean:
	rm -f test_bitio test_huffman test_crc32 test_archive hpack \
	      *.exe
