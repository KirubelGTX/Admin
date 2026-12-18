CC = /home/Arch/Android/Sdk/ndk/28.2.13676358/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android28-clang
CFLAGS = -O0 -g -Wall
TARGET = bootart.so
SRC = bootart.c

all: $(TARGET)

$(TARGET): $(SRC)
	$(CC) $(CFLAGS) -shared -fPIC -o $(TARGET) $(SRC)

clean:
	rm -f $(TARGET) BootArtTarget.class classes.dex

.PHONY: all clean