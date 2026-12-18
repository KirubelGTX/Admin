// usbc.h — shared interface for the USB bulk transport layer.
// Same 4 functions on Android and PC. Android uses /proc + kernel module,
// PC uses libusb, both expose identical API to callers.
#ifndef USBC_H
#define USBC_H

#include <stdint.h>
#include <stddef.h>

#define USBC_TYPE_NORMAL   0x01
#define USBC_TYPE_STREAM   0x02

// function:usbc_init — load module (if needed), open fds. 0 = ok, <0 = error.
int  usbc_init(void);

// function:usbc_send — frame [type][len][payload] and send. returns payload bytes sent or <0.
int  usbc_send(uint8_t type, const void *buf, size_t len);

// function:usbc_recv — read one framed message. returns payload bytes or <0. 0 = EOF (detached).
int  usbc_recv(uint8_t *type, void *buf, size_t maxlen);

// function:usbc_deinit — stop thread, unload via ConHelper, close fds, rebind UDC. returns 0 on success, -EIO on unload fail.
int  usbc_deinit(void);

#endif