/*
 * Copyright (c) 2024 OpenHarmony Lenovo wt86528 port
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

/*
 * Bluetooth vendor library for wt86528 (MSM8916 + WCN3620).
 *
 * The kernel btqcomsmd driver exposes the WCN3620 controller as hci0 over
 * RPMSG/SMD.  The OpenHarmony HDF HCI service wants an H4 byte-stream file
 * descriptor, while the kernel HCI user channel is a packet socket.  This
 * library connects the two through a socketpair plus a small framing bridge.
 */

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>

#ifndef AF_BLUETOOTH
#define AF_BLUETOOTH 31
#endif
#ifndef BTPROTO_HCI
#define BTPROTO_HCI 1
#endif
#ifndef HCI_CHANNEL_USER
#define HCI_CHANNEL_USER 1
#endif

struct wt_bt_sockaddr_hci {
    sa_family_t hci_family;
    unsigned short hci_dev;
    unsigned short hci_channel;
};

typedef enum {
    HCI_CMD,
    HCI_EVT,
    HCI_ACL_OUT,
    HCI_ACL_IN,
    HCI_MAX_CHANNEL
} hci_channels_t;

typedef enum {
    BTC_OP_RESULT_SUCCESS,
    BTC_OP_RESULT_FAIL,
} BtOpResultT;

typedef enum {
    BT_OP_POWER_ON,
    BT_OP_POWER_OFF,
    BT_OP_HCI_CHANNEL_OPEN,
    BT_OP_HCI_CHANNEL_CLOSE,
    BT_OP_INIT,
    BT_OP_GET_LPM_TIMER,
    BT_OP_LPM_ENABLE,
    BT_OP_LPM_DISABLE,
    BT_OP_WAKEUP_LOCK,
    BT_OP_WAKEUP_UNLOCK,
    BT_OP_EVENT_CALLBACK
} BtOpcodeT;

typedef void (*InitCallback)(BtOpResultT result);
typedef void *(*MallocCallback)(int size);
typedef void (*FreeCallback)(void *buf);
typedef size_t (*CmdXmitCallback)(uint16_t opcode, void *pBuf);

typedef struct {
    size_t size;
    InitCallback initCb;
    MallocCallback alloc;
    FreeCallback dealloc;
    CmdXmitCallback xmitCb;
} BtVendorCallbacksT;

typedef struct {
    size_t size;
    int (*init)(const BtVendorCallbacksT *pCb, unsigned char *localBdaddr);
    int (*op)(BtOpcodeT opcode, void *param);
    void (*close)(void);
} BtVendorInterfaceT;

typedef struct {
    uint16_t event;
    uint16_t len;
    uint16_t offset;
    uint16_t layer_specific;
    uint8_t data[];
} HC_BT_HDR;

#define H4_PACKET_MAX 4096

static BtVendorCallbacksT g_callbacks;
static int g_hci_fd = -1;
static int g_stream_fd = -1;
static int g_peer_fd = -1;
static pthread_t g_bridge_thread;
static int g_bridge_started = 0;
static volatile int g_bridge_stop = 0;

struct h4_header_desc {
    size_t header_size;
    size_t length_offset;
    size_t length_size;
};

static int h4_type_desc(uint8_t type, struct h4_header_desc *desc)
{
    switch (type) {
        case 0x01: /* HCI_COMMAND_PKT */
            desc->header_size = 3;
            desc->length_offset = 2;
            desc->length_size = 1;
            return 0;
        case 0x02: /* HCI_ACLDATA_PKT */
            desc->header_size = 4;
            desc->length_offset = 2;
            desc->length_size = 2;
            return 0;
        case 0x03: /* HCI_SCODATA_PKT */
            desc->header_size = 3;
            desc->length_offset = 2;
            desc->length_size = 1;
            return 0;
        case 0x04: /* HCI_EVENT_PKT */
            desc->header_size = 2;
            desc->length_offset = 1;
            desc->length_size = 1;
            return 0;
        case 0x05: /* HCI_ISODATA_PKT */
            desc->header_size = 4;
            desc->length_offset = 2;
            desc->length_size = 2;
            return 0;
        default:
            return -1;
    }
}

static int write_all(int fd, const uint8_t *buf, size_t len)
{
    size_t off = 0;
    while (off < len) {
        ssize_t ret = write(fd, buf + off, len - off);
        if (ret > 0) {
            off += (size_t)ret;
        } else if (ret < 0 && errno == EINTR) {
            continue;
        } else if (ret < 0 && errno == EAGAIN) {
            usleep(1000);
            continue;
        } else {
            return -1;
        }
    }
    return 0;
}

static void *h4_bridge_thread(void *arg)
{
    (void)arg;
    uint8_t host_buf[H4_PACKET_MAX];
    size_t host_len = 0;
    uint8_t io_buf[2048];

    while (!g_bridge_stop) {
        struct pollfd pfds[2] = {
            { .fd = g_peer_fd, .events = POLLIN, .revents = 0 },
            { .fd = g_hci_fd, .events = POLLIN, .revents = 0 },
        };
        int ret = poll(pfds, 2, 100);
        if (ret < 0) {
            if (errno == EINTR) {
                continue;
            }
            break;
        }
        if (ret == 0) {
            continue;
        }
        if ((pfds[0].revents & (POLLIN | POLLHUP | POLLERR)) != 0) {
            ssize_t n = read(g_peer_fd, io_buf, sizeof(io_buf));
            if (n <= 0) {
                if (n < 0 && (errno == EINTR || errno == EAGAIN)) {
                    continue;
                }
                break;
            }
            if (host_len + (size_t)n > sizeof(host_buf)) {
                host_len = 0;
                break;
            }
            memcpy(host_buf + host_len, io_buf, (size_t)n);
            host_len += (size_t)n;

            while (host_len > 0) {
                struct h4_header_desc desc;
                if (h4_type_desc(host_buf[0], &desc) != 0) {
                    fprintf(stderr, "bt_vendor_wt86528: bad H4 type 0x%02x\n", host_buf[0]);
                    host_len = 0;
                    break;
                }
                if (host_len < 1 + desc.header_size) {
                    break;
                }
                size_t data_len = 0;
                for (size_t i = 0; i < desc.length_size; i++) {
                    data_len |= (size_t)host_buf[1 + desc.length_offset + i] << (8 * i);
                }
                size_t total = 1 + desc.header_size + data_len;
                if (total > sizeof(host_buf)) {
                    fprintf(stderr, "bt_vendor_wt86528: oversized HCI packet %zu\n", total);
                    host_len = 0;
                    break;
                }
                if (host_len < total) {
                    break;
                }
                ssize_t sent;
                do {
                    sent = send(g_hci_fd, host_buf, total, 0);
                } while (sent < 0 && errno == EINTR);
                if (sent < 0) {
                    fprintf(stderr, "bt_vendor_wt86528: send HCI packet failed: %s\n",
                        strerror(errno));
                    g_bridge_stop = 1;
                    break;
                }
                memmove(host_buf, host_buf + total, host_len - total);
                host_len -= total;
            }
        }
        if ((pfds[1].revents & (POLLIN | POLLHUP | POLLERR)) != 0) {
            ssize_t n = recv(g_hci_fd, io_buf, sizeof(io_buf), 0);
            if (n <= 0) {
                if (n < 0 && (errno == EINTR || errno == EAGAIN)) {
                    continue;
                }
                break;
            }
            if (write_all(g_peer_fd, io_buf, (size_t)n) != 0) {
                break;
            }
        }
    }
    return NULL;
}

static void close_bridge(void)
{
    g_bridge_stop = 1;
    if (g_stream_fd >= 0) {
        shutdown(g_stream_fd, SHUT_RDWR);
    }
    if (g_peer_fd >= 0) {
        shutdown(g_peer_fd, SHUT_RDWR);
    }
    if (g_bridge_started) {
        pthread_join(g_bridge_thread, NULL);
        g_bridge_started = 0;
    }
    if (g_stream_fd >= 0) {
        close(g_stream_fd);
        g_stream_fd = -1;
    }
    if (g_peer_fd >= 0) {
        close(g_peer_fd);
        g_peer_fd = -1;
    }
    if (g_hci_fd >= 0) {
        close(g_hci_fd);
        g_hci_fd = -1;
    }
}

static int open_hci_user_channel(void)
{
    int fd = socket(AF_BLUETOOTH, SOCK_RAW | SOCK_CLOEXEC, BTPROTO_HCI);
    if (fd < 0) {
        fprintf(stderr, "bt_vendor_wt86528: HCI socket failed: %s\n", strerror(errno));
        return -1;
    }

    struct wt_bt_sockaddr_hci addr;
    memset(&addr, 0, sizeof(addr));
    addr.hci_family = AF_BLUETOOTH;
    addr.hci_dev = 0;
    addr.hci_channel = HCI_CHANNEL_USER;

    for (int i = 0; i < 50; i++) {
        if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) == 0) {
            return fd;
        }
        if (errno != EBUSY && errno != ENODEV && errno != EAGAIN) {
            break;
        }
        usleep(100000);
    }
    fprintf(stderr, "bt_vendor_wt86528: bind hci0 user channel failed: %s\n", strerror(errno));
    close(fd);
    return -1;
}

static int open_bridge(void)
{
    if (g_stream_fd >= 0) {
        return 0;
    }
    int hci_fd = open_hci_user_channel();
    if (hci_fd < 0) {
        return -1;
    }
    int sv[2] = {-1, -1};
    if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, sv) != 0) {
        fprintf(stderr, "bt_vendor_wt86528: socketpair failed: %s\n", strerror(errno));
        close(hci_fd);
        return -1;
    }
    g_hci_fd = hci_fd;
    g_stream_fd = sv[0];
    g_peer_fd = sv[1];
    g_bridge_stop = 0;
    if (pthread_create(&g_bridge_thread, NULL, h4_bridge_thread, NULL) != 0) {
        fprintf(stderr, "bt_vendor_wt86528: bridge thread failed\n");
        close_bridge();
        return -1;
    }
    g_bridge_started = 1;
    return 0;
}

static void *init_callback_thread(void *arg)
{
    (void)arg;
    usleep(20000);
    BtVendorCallbacksT cb = g_callbacks;
    if (cb.initCb != NULL) {
        cb.initCb(BTC_OP_RESULT_SUCCESS);
    }
    return NULL;
}

static int vendor_init(const BtVendorCallbacksT *p_cb, unsigned char *local_bdaddr)
{
    (void)local_bdaddr;
    if (p_cb == NULL) {
        return -1;
    }
    g_callbacks = *p_cb;
    g_callbacks.size = sizeof(g_callbacks);
    return 0;
}

static int vendor_op(BtOpcodeT opcode, void *param)
{
    switch (opcode) {
        case BT_OP_POWER_ON:
        case BT_OP_POWER_OFF:
            return 0;
        case BT_OP_HCI_CHANNEL_OPEN: {
            if (param == NULL) {
                return -1;
            }
            if (open_bridge() != 0) {
                return 0;
            }
            int *fd_array = (int *)param;
            for (int i = 0; i < HCI_MAX_CHANNEL; i++) {
                fd_array[i] = g_stream_fd;
            }
            return 1;
        }
        case BT_OP_HCI_CHANNEL_CLOSE:
            close_bridge();
            return 0;
        case BT_OP_INIT: {
            pthread_t tid;
            pthread_attr_t attr;
            pthread_attr_init(&attr);
            pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
            if (pthread_create(&tid, &attr, init_callback_thread, NULL) != 0) {
                if (g_callbacks.initCb != NULL) {
                    g_callbacks.initCb(BTC_OP_RESULT_SUCCESS);
                }
            }
            pthread_attr_destroy(&attr);
            return 0;
        }
        case BT_OP_GET_LPM_TIMER:
            if (param != NULL) {
                *(uint32_t *)param = 0;
            }
            return 0;
        case BT_OP_LPM_ENABLE:
        case BT_OP_LPM_DISABLE:
        case BT_OP_WAKEUP_LOCK:
        case BT_OP_WAKEUP_UNLOCK:
        case BT_OP_EVENT_CALLBACK:
            return 0;
        default:
            return 0;
    }
}

static void vendor_close(void)
{
    close_bridge();
    memset(&g_callbacks, 0, sizeof(g_callbacks));
}

const BtVendorInterfaceT BLUETOOTH_VENDOR_LIB_INTERFACE = {
    .size = sizeof(BtVendorInterfaceT),
    .init = vendor_init,
    .op = vendor_op,
    .close = vendor_close,
};
