// Authenticator.cc — SecureBox userspace auth client (JNI).
// Ports test3.c logic into a shared lib loaded by AuthBridge.kt.
// User password → AES-256 key. Random X/Y (4 digits each) + 8-byte nonce.
// Plaintext = "XXXXYYYY"+nonce. Encrypt → write [8-byte LE addr of
// g_recv_buf][16-byte cipher] to /proc/sb. Kernel (SecureBox.ko) decrypts
// with its own extracted password, computes X+Y, echoes nonce, encrypts,
// copy_to_user to g_recv_buf. We decrypt, verify digits + nonce + sum.
// Match = authenticated. No disk, no sha file. Status: 1=ok, 0=wrong,
// -1=no /proc/sb, -2=crypto selfcheck fail, -3=write fail, -4=random fail.

#include <jni.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <sys/syscall.h>

typedef uint8_t  u8;
typedef uint32_t u32;
typedef uint64_t u64;

// g_recv_buf — 64-byte aligned static buffer; kernel copy_to_user writes 16-byte answer here.
static u8 g_recv_buf[64] __attribute__((aligned(16)));

static const u8 SBOX[256] = {
    0x63,0x7c,0x77,0x7b,0xf2,0x6b,0x6f,0xc5,0x30,0x01,0x67,0x2b,0xfe,0xd7,0xab,0x76,
    0xca,0x82,0xc9,0x7d,0xfa,0x59,0x47,0xf0,0xad,0xd4,0xa2,0xaf,0x9c,0xa4,0x72,0xc0,
    0xb7,0xfd,0x93,0x26,0x36,0x3f,0xf7,0xcc,0x34,0xa5,0xe5,0xf1,0x71,0xd8,0x31,0x15,
    0x04,0xc7,0x23,0xc3,0x18,0x96,0x05,0x9a,0x07,0x12,0x80,0xe2,0xeb,0x27,0xb2,0x75,
    0x09,0x83,0x2c,0x1a,0x1b,0x6e,0x5a,0xa0,0x52,0x3b,0xd6,0xb3,0x29,0xe3,0x2f,0x84,
    0x53,0xd1,0x00,0xed,0x20,0xfc,0xb1,0x5b,0x6a,0xcb,0xbe,0x39,0x4a,0x4c,0x58,0xcf,
    0xd0,0xef,0xaa,0xfb,0x43,0x4d,0x33,0x85,0x45,0xf9,0x02,0x7f,0x50,0x3c,0x9f,0xa8,
    0x51,0xa3,0x40,0x8f,0x92,0x9d,0x38,0xf5,0xbc,0xb6,0xda,0x21,0x10,0xff,0xf3,0xd2,
    0xcd,0x0c,0x13,0xec,0x5f,0x97,0x44,0x17,0xc4,0xa7,0x7e,0x3d,0x64,0x5d,0x19,0x73,
    0x60,0x81,0x4f,0xdc,0x22,0x2a,0x90,0x88,0x46,0xee,0xb8,0x14,0xde,0x5e,0x0b,0xdb,
    0xe0,0x32,0x3a,0x0a,0x49,0x06,0x24,0x5c,0xc2,0xd3,0xac,0x62,0x91,0x95,0xe4,0x79,
    0xe7,0xc8,0x37,0x6d,0x8d,0xd5,0x4e,0xa9,0x6c,0x56,0xf4,0xea,0x65,0x7a,0xae,0x08,
    0xba,0x78,0x25,0x2e,0x1c,0xa6,0xb4,0xc6,0xe8,0xdd,0x74,0x1f,0x4b,0xbd,0x8b,0x8a,
    0x70,0x3e,0xb5,0x66,0x48,0x03,0xf6,0x0e,0x61,0x35,0x57,0xb9,0x86,0xc1,0x1d,0x9e,
    0xe1,0xf8,0x98,0x11,0x69,0xd9,0x8e,0x94,0x9b,0x1e,0x87,0xe9,0xce,0x55,0x28,0xdf,
    0x8c,0xa1,0x89,0x0d,0xbf,0xe6,0x42,0x68,0x41,0x99,0x2d,0x0f,0xb0,0x54,0xbb,0x16
};

static const u8 INV_SBOX[256] = {
    0x52,0x09,0x6a,0xd5,0x30,0x36,0xa5,0x38,0xbf,0x40,0xa3,0x9e,0x81,0xf3,0xd7,0xfb,
    0x7c,0xe3,0x39,0x82,0x9b,0x2f,0xff,0x87,0x34,0x8e,0x43,0x44,0xc4,0xde,0xe9,0xcb,
    0x54,0x7b,0x94,0x32,0xa6,0xc2,0x23,0x3d,0xee,0x4c,0x95,0x0b,0x42,0xfa,0xc3,0x4e,
    0x08,0x2e,0xa1,0x66,0x28,0xd9,0x24,0xb2,0x76,0x5b,0xa2,0x49,0x6d,0x8b,0xd1,0x25,
    0x72,0xf8,0xf6,0x64,0x86,0x68,0x98,0x16,0xd4,0xa4,0x5c,0xcc,0x5d,0x65,0xb6,0x92,
    0x6c,0x70,0x48,0x50,0xfd,0xed,0xb9,0xda,0x5e,0x15,0x46,0x57,0xa7,0x8d,0x9d,0x84,
    0x90,0xd8,0xab,0x00,0x8c,0xbc,0xd3,0x0a,0xf7,0xe4,0x58,0x05,0xb8,0xb3,0x45,0x06,
    0xd0,0x2c,0x1e,0x8f,0xca,0x3f,0x0f,0x02,0xc1,0xaf,0xbd,0x03,0x01,0x13,0x8a,0x6b,
    0x3a,0x91,0x11,0x41,0x4f,0x67,0xdc,0xea,0x97,0xf2,0xcf,0xce,0xf0,0xb4,0xe6,0x73,
    0x96,0xac,0x74,0x22,0xe7,0xad,0x35,0x85,0xe2,0xf9,0x37,0xe8,0x1c,0x75,0xdf,0x6e,
    0x47,0xf1,0x1a,0x71,0x1d,0x29,0xc5,0x89,0x6f,0xb7,0x62,0x0e,0xaa,0x18,0xbe,0x1b,
    0xfc,0x56,0x3e,0x4b,0xc6,0xd2,0x79,0x20,0x9a,0xdb,0xc0,0xfe,0x78,0xcd,0x5a,0xf4,
    0x1f,0xdd,0xa8,0x33,0x88,0x07,0xc7,0x31,0xb1,0x12,0x10,0x59,0x27,0x80,0xec,0x5f,
    0x60,0x51,0x7f,0xa9,0x19,0xb5,0x4a,0x0d,0x2d,0xe5,0x7a,0x9f,0x93,0xc9,0x9c,0xef,
    0xa0,0xe0,0x3b,0x4d,0xae,0x2a,0xf5,0xb0,0xc8,0xeb,0xbb,0x3c,0x83,0x53,0x99,0x61,
    0x17,0x2b,0x04,0x7e,0xba,0x77,0xd6,0x26,0xe1,0x69,0x14,0x63,0x55,0x21,0x0c,0x7d
};

static const u8 RCON[10] = { 0x01,0x02,0x04,0x08,0x10,0x20,0x40,0x80,0x1b,0x36 };

// function:gmul — GF(2^8) multiply, AES polynomial 0x11b. calls: nothing.
static u8 gmul(u8 a, u8 b) {
    u8 p = 0;
    int i;
    for (i = 0; i < 8; i++) {
        u8 hi;
        if (b & 1) p ^= a;
        hi = a & 0x80;
        a = (u8)(a << 1);
        if (hi) a ^= 0x1b;
        b >>= 1;
    }
    return p;
}

// function:rotWord — rotate 32-bit word left by 8. calls: nothing.
static u32 rotWord(u32 w) { return (w << 8) | (w >> 24); }

// function:subWord — apply S-box per byte of word. calls: nothing.
static u32 subWord(u32 w) {
    return ((u32)SBOX[(w >> 24) & 0xff] << 24) |
           ((u32)SBOX[(w >> 16) & 0xff] << 16) |
           ((u32)SBOX[(w >> 8) & 0xff] << 8) |
           ((u32)SBOX[w & 0xff]);
}

// function:expandKey — AES-256 key expansion, 240 bytes. calls: rotWord, subWord.
static void expandKey(const u8 key[32], u8 rk[240]) {
    u32 w[60];
    int i;
    for (i = 0; i < 8; i++)
        w[i] = ((u32)key[4*i] << 24) | ((u32)key[4*i+1] << 16) |
               ((u32)key[4*i+2] << 8) | (u32)key[4*i+3];
    for (i = 8; i < 60; i++) {
        u32 temp = w[i-1];
        if (i % 8 == 0)      temp = subWord(rotWord(temp)) ^ ((u32)RCON[i/8 - 1] << 24);
        else if (i % 8 == 4) temp = subWord(temp);
        w[i] = w[i-8] ^ temp;
    }
    for (i = 0; i < 60; i++) {
        rk[4*i]   = (u8)(w[i] >> 24);
        rk[4*i+1] = (u8)(w[i] >> 16);
        rk[4*i+2] = (u8)(w[i] >> 8);
        rk[4*i+3] = (u8)(w[i]);
    }
}

// function:addRoundKey — XOR state with 16-byte roundkey slice. calls: nothing.
static void addRoundKey(u8 s[16], const u8 *rk) { int i; for (i = 0; i < 16; i++) s[i] ^= rk[i]; }

// function:subBytes — apply S-box per byte. calls: nothing.
static void subBytes(u8 s[16]) { int i; for (i = 0; i < 16; i++) s[i] = SBOX[s[i]]; }

// function:invSubBytes — apply inverse S-box per byte. calls: nothing.
static void invSubBytes(u8 s[16]) { int i; for (i = 0; i < 16; i++) s[i] = INV_SBOX[s[i]]; }

// function:shiftRows — row r left by r. calls: memcpy.
static void shiftRows(u8 s[16]) {
    u8 t[16]; int r, c;
    for (r = 0; r < 4; r++) for (c = 0; c < 4; c++) t[4*c+r] = s[4*((c+r)&3)+r];
    memcpy(s, t, 16);
}

// function:invShiftRows — row r right by r. calls: memcpy.
static void invShiftRows(u8 s[16]) {
    u8 t[16]; int r, c;
    for (r = 0; r < 4; r++) for (c = 0; c < 4; c++) t[4*c+r] = s[4*((c-r+4)&3)+r];
    memcpy(s, t, 16);
}

// function:mixColumns — mix each 4-byte column. calls: gmul.
static void mixColumns(u8 s[16]) {
    int c;
    for (c = 0; c < 4; c++) {
        u8 *col = s + 4*c;
        u8 a0 = col[0], a1 = col[1], a2 = col[2], a3 = col[3];
        col[0] = gmul(a0,2) ^ gmul(a1,3) ^ a2 ^ a3;
        col[1] = a0 ^ gmul(a1,2) ^ gmul(a2,3) ^ a3;
        col[2] = a0 ^ a1 ^ gmul(a2,2) ^ gmul(a3,3);
        col[3] = gmul(a0,3) ^ a1 ^ a2 ^ gmul(a3,2);
    }
}

// function:invMixColumns — inverse column mix. calls: gmul.
static void invMixColumns(u8 s[16]) {
    int c;
    for (c = 0; c < 4; c++) {
        u8 *col = s + 4*c;
        u8 a0 = col[0], a1 = col[1], a2 = col[2], a3 = col[3];
        col[0] = gmul(a0,14) ^ gmul(a1,11) ^ gmul(a2,13) ^ gmul(a3,9);
        col[1] = gmul(a0,9) ^ gmul(a1,14) ^ gmul(a2,11) ^ gmul(a3,13);
        col[2] = gmul(a0,13) ^ gmul(a1,9) ^ gmul(a2,14) ^ gmul(a3,11);
        col[3] = gmul(a0,11) ^ gmul(a1,13) ^ gmul(a2,9) ^ gmul(a3,14);
    }
}

// function:encryptBlock — AES-256 ECB encrypt one 16-byte block. calls: addRoundKey, subBytes, shiftRows, mixColumns, memcpy.
static void encryptBlock(const u8 rk[240], const u8 in[16], u8 out[16]) {
    u8 s[16]; int r;
    memcpy(s, in, 16);
    addRoundKey(s, rk + 0);
    for (r = 1; r < 14; r++) {
        subBytes(s); shiftRows(s); mixColumns(s); addRoundKey(s, rk + r*16);
    }
    subBytes(s); shiftRows(s); addRoundKey(s, rk + 14*16);
    memcpy(out, s, 16);
}

// function:decryptBlock — AES-256 ECB decrypt one 16-byte block. calls: addRoundKey, invSubBytes, invShiftRows, invMixColumns, memcpy.
static void decryptBlock(const u8 rk[240], const u8 in[16], u8 out[16]) {
    u8 s[16]; int r;
    memcpy(s, in, 16);
    addRoundKey(s, rk + 14*16);
    for (r = 13; r >= 1; r--) {
        invShiftRows(s); invSubBytes(s); addRoundKey(s, rk + r*16); invMixColumns(s);
    }
    invShiftRows(s); invSubBytes(s); addRoundKey(s, rk + 0);
    memcpy(out, s, 16);
}

// function:makeKey — zero-pad password to 32 bytes, truncate if longer. calls: memcpy, memset, strlen.
static void makeKey(const char *pw, u8 key[32]) {
    size_t n = strlen(pw);
    memset(key, 0, 32);
    if (n > 32) n = 32;
    memcpy(key, pw, n);
}

// function:fillRandom — fills buf with len bytes from getrandom syscall, retries EINTR. 0 ok, -1 fail. calls: syscall, errno.
static int fillRandom(u8 *buf, size_t len) {
    while (len > 0) {
        long n = syscall(SYS_getrandom, buf, len, 0);
        if (n < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        buf += (size_t)n;
        len -= (size_t)n;
    }
    return 0;
}

// function:selfCheck — local AES-256 encrypt/decrypt round-trip, 0 ok, -1 fail. calls: makeKey, expandKey, encryptBlock, decryptBlock.
static int selfCheck(void) {
    u8 k[32], rk[240], in[16], enc[16], back[16];
    int i;
    memset(in, 0xAB, 16);
    makeKey("selftest", k);
    expandKey(k, rk);
    encryptBlock(rk, in, enc);
    decryptBlock(rk, enc, back);
    for (i = 0; i < 16; i++) if (back[i] != in[i]) return -1;
    return 0;
}

extern "C" {

// function:Java_device_admin_AuthBridge_nativeVerify — JNI entry, called from AuthBridge.kt. runs full SecureBox auth challenge, returns status int. calls: selfCheck, fillRandom, makeKey, expandKey, encryptBlock, decryptBlock, open, write, close.
JNIEXPORT jint JNICALL
Java_device_admin_AuthBridge_nativeVerify(JNIEnv* env, jobject /*thiz*/, jstring jpassword) {
    if (!jpassword) return 0;
    const char* cpw = env->GetStringUTFChars(jpassword, nullptr);
    if (!cpw) return 0;
    char password[64];
    strncpy(password, cpw, sizeof(password) - 1);
    password[sizeof(password) - 1] = '\0';
    env->ReleaseStringUTFChars(jpassword, cpw);

    if (selfCheck() != 0) return -2;

    u8 key[32], rk[240];
    u8 plain[16], cipher[16], payload[24];
    u8 rnd[4], nonce[8];
    u32 r;
    int x, y, expected, got, fd, i;
    u8 answerCipher[16], answerPlain[16];

    if (fillRandom(rnd, 4) != 0) return -4;
    r = ((u32)rnd[0] << 24) | ((u32)rnd[1] << 16) | ((u32)rnd[2] << 8) | (u32)rnd[3];
    x = 1000 + (int)(r % 9000);

    if (fillRandom(rnd, 4) != 0) return -4;
    r = ((u32)rnd[0] << 24) | ((u32)rnd[1] << 16) | ((u32)rnd[2] << 8) | (u32)rnd[3];
    y = 1000 + (int)(r % 9000);

    if (fillRandom(nonce, 8) != 0) return -4;

    expected = x + y;

    plain[0] = '0' + ((x / 1000) % 10);
    plain[1] = '0' + ((x / 100) % 10);
    plain[2] = '0' + ((x / 10) % 10);
    plain[3] = '0' + (x % 10);
    plain[4] = '0' + ((y / 1000) % 10);
    plain[5] = '0' + ((y / 100) % 10);
    plain[6] = '0' + ((y / 10) % 10);
    plain[7] = '0' + (y % 10);
    memcpy(plain + 8, nonce, 8);

    makeKey(password, key);
    expandKey(key, rk);
    encryptBlock(rk, plain, cipher);

    memset(g_recv_buf, 0, sizeof(g_recv_buf));
    u64 addr = (u64)(uintptr_t)g_recv_buf;
    memcpy(payload, &addr, 8);
    memcpy(payload + 8, cipher, 16);

    fd = open("/proc/sb", O_WRONLY);
    if (fd < 0) return -1;

    ssize_t w = write(fd, payload, sizeof(payload));
    close(fd);
    if (w != (ssize_t)sizeof(payload)) return -3;

    memcpy(answerCipher, g_recv_buf, 16);
    decryptBlock(rk, answerCipher, answerPlain);

    for (i = 0; i < 8; i++) {
        if (answerPlain[i] < '0' || answerPlain[i] > '9') return 0;
    }
    for (i = 0; i < 8; i++) {
        if (answerPlain[8 + i] != nonce[i]) return 0;
    }
    got = 0;
    for (i = 0; i < 8; i++) got = got * 10 + (answerPlain[i] - '0');

    if (got != expected) return 0;
    return 1;
}

} // extern "C"