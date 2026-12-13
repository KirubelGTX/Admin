# Makefile — builds FakeInit static aarch64 binary for Android boot ramdisk.
CXX      := aarch64-linux-gnu-g++
CXXFLAGS := -static -O3 -funroll-loops -Wall -lm
TARGET   := FakeInit

all: $(TARGET)

$(TARGET): FakeInit.cc include/FontEngine.cc include/FontEngine.h include/stb_truetype.h
	$(CXX) $(CXXFLAGS) -o $@ FakeInit.cc

clean:
	rm -f $(TARGET)