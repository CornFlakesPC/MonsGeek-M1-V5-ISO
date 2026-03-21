// Copyright 2024 Su (@isuua)
// Copyright 2026 Dennis Marttinen (@twelho)
// SPDX-License-Identifier: GPL-2.0-or-later

/* UART protocol implementation for the external BT/2.4G wireless module.
 * Handles packet framing, ACK/retry, and command dispatch.  The on-wire
 * format is unchanged from the vendor implementation. */

#include "quantum.h"
#include "module.h"
#include "smsg.h"
#include "uart.h"

#ifndef MD_BAUD_RATE
#    define MD_BAUD_RATE 115200
#endif

#ifndef MD_SEND_PKT_TIMEOUT
#    define MD_SEND_PKT_TIMEOUT 10
#endif

#ifndef MD_SEND_PKT_RETRY
#    define MD_SEND_PKT_RETRY 40
#endif

#ifndef MD_SEND_PKT_PAYLOAD_MAX
#    define MD_SEND_PKT_PAYLOAD_MAX ((MD_RAW_SIZE) + 4)
#endif

#ifndef MD_RAW_SIZE
#    define MD_RAW_SIZE 32
#endif

#ifndef MD_BT1_NAME
#    define MD_BT1_NAME MANUFACTURER " " PRODUCT " - #1"
#endif
#ifndef MD_BT2_NAME
#    define MD_BT2_NAME MANUFACTURER " " PRODUCT " - #2"
#endif
#ifndef MD_BT3_NAME
#    define MD_BT3_NAME MANUFACTURER " " PRODUCT " - #3"
#endif
#ifndef MD_BT4_NAME
#    define MD_BT4_NAME MANUFACTURER " " PRODUCT " - #4"
#endif
#ifndef MD_BT5_NAME
#    define MD_BT5_NAME MANUFACTURER " " PRODUCT " - #5"
#endif

#ifndef MD_DONGLE_MANUFACTURER
#    define MD_DONGLE_MANUFACTURER MANUFACTURER
#endif
#ifndef MD_DONGLE_PRODUCT
#    define MD_DONGLE_PRODUCT PRODUCT " - Dongle"
#endif

#define USBCONCAT(a, b) a##b
#define USBSTR(s)       USBCONCAT(L, s)

/* ------------------------------------------------------------------ */
/* Module state                                                         */
/* ------------------------------------------------------------------ */

typedef struct {
    uint8_t state;
    uint8_t indicator;
    uint8_t version;
    uint8_t bat;
} md_info_t;

static md_info_t md_info = {
    .state     = MD_STATE_NONE,
    .indicator = 0,
    .version   = 0,
    .bat       = 100,
};

static uint8_t md_pkt_payload[MD_SEND_PKT_PAYLOAD_MAX];
static uint8_t md_rev_payload[MD_SEND_PKT_PAYLOAD_MAX];
static uint8_t md_raw_payload[MD_RAW_SIZE];

/* ------------------------------------------------------------------ */
/* Checksum                                                             */
/* ------------------------------------------------------------------ */

static bool md_check_sum(const uint8_t *data, uint32_t length) {
    uint8_t sum = 0;
    for (uint32_t i = 0; i < (length - 1); i++) sum += data[i];
    return sum == data[length - 1];
}

static void md_calc_check_sum(uint8_t *data, uint32_t length) {
    uint8_t sum = 0;
    for (uint32_t i = 0; i < length; i++) sum += data[i];
    data[length] = sum;
}

/* ------------------------------------------------------------------ */
/* ACK                                                                  */
/* ------------------------------------------------------------------ */

static void md_send_ack(void) {
    uint8_t ack[3] = {0x61, 0x0D, 0x0A};
    uart_transmit(ack, sizeof(ack));
}

/* ------------------------------------------------------------------ */
/* Receive callbacks (weak defaults)                                    */
/* ------------------------------------------------------------------ */

__attribute__((weak)) bool md_receive_process_user(uint8_t *pdata, uint8_t len) { return true; }

__attribute__((weak)) bool md_receive_process_kb(uint8_t *pdata, uint8_t len);
bool md_receive_process_kb(uint8_t *pdata, uint8_t len) {
    return md_receive_process_user(pdata, len);
}

__attribute__((weak)) void md_receive_raw_cb(uint8_t *pdata, uint8_t len) {}
__attribute__((weak)) void md_receive_host_cb(bool resume) {}

/* ------------------------------------------------------------------ */
/* Receive task — process at most one payload per call                  */
/* ------------------------------------------------------------------ */

static void md_receive_task(void) {
    static uint32_t data_count  = 0;
    static uint8_t  data_remain = 0;

    while (uart_available()) {
        uint8_t data = uart_read();

        switch (data_count) {
            case 0:
                switch (data) {
                    case MD_REV_CMD_RAW:
                    case MD_REV_CMD_INDICATOR:
                    case MD_REV_CMD_DEVCTRL:
                    case MD_REV_CMD_BATVOL:
                    case MD_REV_CMD_MD_FW_VERSION:
                    case MD_REV_CMD_HOST_STATE:
                    case 0x61:
                        md_rev_payload[data_count++] = data;
                        data_remain = 2;
                        continue;
                    default:
                        data_count = 0;
                        continue;
                }

            case 1:
                md_rev_payload[data_count++] = data;
                data_remain--;
                continue;

            case 2:
                /* ACK packet: 0x61 0x0D 0x0A */
                if (md_rev_payload[0] == 0x61 && md_rev_payload[1] == 0x0D && data == 0x0A) {
                    if (smsg_get_state() == smsg_state_busy)
                        smsg_set_state(smsg_state_replied);
                    data_count = 0;
                    return;
                }

                /* RAW HID data: variable length */
                if (md_rev_payload[0] == MD_REV_CMD_RAW &&
                    md_rev_payload[1] == MD_REV_CMD_RAW_OUT &&
                    data_count < sizeof(md_rev_payload)) {
                    md_rev_payload[data_count++] = data;
                    data_remain = (data + 1 <= (int)(sizeof(md_rev_payload) - data_count))
                                    ? data + 1
                                    : sizeof(md_rev_payload) - data_count;
                    continue;
                }
                /* Fall through to default accumulator */

            default:
                if (data_count >= sizeof(md_rev_payload)) {
                    data_count = 0;
                    break;
                }
                md_rev_payload[data_count++] = data;
                data_remain--;
                if (data_remain) continue;
                break;
        }

        /* Full packet received — validate and dispatch */
        if (!md_check_sum(md_rev_payload, data_count)) {
            data_count = 0;
            continue;
        }

        md_send_ack();

        if (!md_receive_process_kb(md_rev_payload, data_count)) {
            data_count = 0;
            return;
        }

        switch (md_rev_payload[0]) {
            case MD_REV_CMD_RAW: {
                uint8_t len   = md_rev_payload[2];
                uint8_t *pdata = &md_rev_payload[3];
                if (len == sizeof(md_raw_payload)) {
                    memcpy(md_raw_payload, pdata, len);
                    md_receive_raw_cb(md_raw_payload, len);
                }
            } break;

            case MD_REV_CMD_INDICATOR:
                md_info.indicator = md_rev_payload[1];
                break;

            case MD_REV_CMD_DEVCTRL:
                switch (md_rev_payload[1]) {
                    case MD_REV_CMD_DEVCTRL_PAIRING:      md_info.state = MD_STATE_PAIRING;      break;
                    case MD_REV_CMD_DEVCTRL_CONNECTED:     md_info.state = MD_STATE_CONNECTED;     break;
                    case MD_REV_CMD_DEVCTRL_DISCONNECTED:  md_info.state = MD_STATE_DISCONNECTED;  break;
                    case MD_REV_CMD_DEVCTRL_REJECT:        md_info.state = MD_STATE_REJECT;        break;
                    default: break;
                }
                break;

            case MD_REV_CMD_BATVOL:
                md_info.bat = md_rev_payload[1];
                break;

            case MD_REV_CMD_MD_FW_VERSION:
                md_info.version = md_rev_payload[1];
                break;

            case MD_REV_CMD_HOST_STATE:
                md_receive_host_cb(md_rev_payload[1] == MD_REV_CMD_HOST_STATE_RESUME);
                break;

            default:
                break;
        }

        data_count = 0;
    }
}

/* ------------------------------------------------------------------ */
/* Send task — ACK/retry state machine for queued packets               */
/* ------------------------------------------------------------------ */

static void md_send_task(void) {
    static uint32_t send_timer = 0;
    static uint8_t  send_retry = 0;

    switch (smsg_get_state()) {
        case smsg_state_busy:
            if (sync_timer_elapsed32(send_timer) > MD_SEND_PKT_TIMEOUT) {
                send_retry = 0;
                smsg_set_state(smsg_state_retry);
            }
            break;

        case smsg_state_retry:
            if (++send_retry > MD_SEND_PKT_RETRY) {
                send_retry = 0;
                smsg_pop();
            }
            smsg_set_state(smsg_state_free);
            break;

        case smsg_state_replied:
            smsg_pop();
            smsg_set_state(smsg_state_free);
            /* Fall through to send next packet immediately */

        case smsg_state_free: {
            uint32_t size = smsg_peek(md_pkt_payload);
            if (size) {
                md_send_pkt(md_pkt_payload, size);
                send_timer = sync_timer_read32();
                smsg_set_state(smsg_state_busy);
            }
        } break;

        default:
            break;
    }
}

/* ------------------------------------------------------------------ */
/* Init and main task                                                   */
/* ------------------------------------------------------------------ */

void md_init(void) {
    uart_init(MD_BAUD_RATE);
    smsg_init();
}

void md_main_task(void) {
    md_send_task();
    md_receive_task();
}

/* ------------------------------------------------------------------ */
/* State accessors                                                      */
/* ------------------------------------------------------------------ */

uint8_t *md_getp_state(void)     { return &md_info.state; }
uint8_t *md_getp_bat(void)       { return &md_info.bat; }
uint8_t *md_getp_indicator(void) { return &md_info.indicator; }
uint8_t  md_get_version(void)    { return md_info.version; }

/* ------------------------------------------------------------------ */
/* Packet send (raw UART transmit)                                      */
/* ------------------------------------------------------------------ */

void md_send_pkt(uint8_t *data, uint32_t len) {
    if (data && len) uart_transmit(data, len);
}

/* ------------------------------------------------------------------ */
/* HID report sends                                                     */
/* ------------------------------------------------------------------ */

void md_send_kb(uint8_t *data) {
    uint8_t sdata[MD_SND_CMD_KB_LEN + 2] = {0};
    sdata[0] = MD_SND_CMD_SEND_KB;
    memcpy(&sdata[1], data, sizeof(sdata) - 2);
    md_calc_check_sum(sdata, sizeof(sdata) - 1);
    smsg_push(sdata, sizeof(sdata));
}

void md_send_nkro(uint8_t *data) {
    uint8_t sdata[MD_SND_CMD_NKRO_LEN + 2] = {0};
    sdata[0] = MD_SND_CMD_SEND_NKRO;
    memcpy(&sdata[1], data, sizeof(sdata) - 2);
    md_calc_check_sum(sdata, sizeof(sdata) - 1);
    smsg_push(sdata, sizeof(sdata));
}

void md_send_consumer(uint8_t *data) {
    uint8_t sdata[MD_SND_CMD_CONSUMER_LEN + 2] = {0};
    sdata[0] = MD_SND_CMD_SEND_CONSUMER;
    memcpy(&sdata[1], data, sizeof(sdata) - 2);
    md_calc_check_sum(sdata, sizeof(sdata) - 1);
    smsg_push(sdata, sizeof(sdata));
}

void md_send_system(uint8_t *data) {
    uint8_t sdata[MD_SND_CMD_SYSTEM_LEN + 2] = {0};
    sdata[0] = MD_SND_CMD_SEND_SYSTEM;
    memcpy(&sdata[1], data, sizeof(sdata) - 2);
    md_calc_check_sum(sdata, sizeof(sdata) - 1);
    smsg_push(sdata, sizeof(sdata));
}

void md_send_mouse(uint8_t *data) {
    uint8_t sdata[MD_SND_CMD_MOUSE_LEN + 2] = {0};
    sdata[0] = MD_SND_CMD_SEND_MOUSE;
    memcpy(&sdata[1], data, sizeof(sdata) - 2);
    md_calc_check_sum(sdata, sizeof(sdata) - 1);
    smsg_push(sdata, sizeof(sdata));
}

/* ------------------------------------------------------------------ */
/* Device control                                                       */
/* ------------------------------------------------------------------ */

void md_send_devctrl(uint8_t cmd) {
    uint8_t sdata[3] = {0};
    sdata[0] = MD_SND_CMD_DEVCTRL;
    sdata[1] = cmd;
    md_calc_check_sum(sdata, sizeof(sdata) - 1);
    smsg_push(sdata, sizeof(sdata));
}

void md_send_devctrl_bat(uint8_t cmd) {
    uint8_t sdata[3] = {0};
    sdata[0] = MD_SND_CMD_DEVCTRL_BAT;
    sdata[1] = cmd;
    md_calc_check_sum(sdata, sizeof(sdata) - 1);
    smsg_push(sdata, sizeof(sdata));
}

void md_send_devinfo(const char *name) {
    uint8_t sdata[MD_SND_CMD_DEVINFO_LEN + 3] = {0};
    uint8_t len = strlen(name);
    if (len > MD_SND_CMD_DEVINFO_LEN) return;

    sdata[0] = MD_SND_CMD_SEND_DEVINFO;
    sdata[1] = len;
    memcpy(&sdata[2], name, len);
    md_calc_check_sum(sdata, len + 2);
    smsg_push(sdata, sizeof(sdata));
}

bool md_inquire_bat(void) {
    if (smsg_is_busy()) return false;
    md_send_devctrl(MD_SND_CMD_DEVCTRL_INQVOL);
    return true;
}

/* ------------------------------------------------------------------ */
/* Device change (selects BT/2.4G/USB on the module)                    */
/* ------------------------------------------------------------------ */

__attribute__((weak)) void md_devs_change(uint8_t devs, bool reset) {
    switch (devs) {
        case DEVS_USB:
            md_send_devctrl(MD_SND_CMD_DEVCTRL_USB);
            break;

        case DEVS_2G4:
            md_send_devctrl(MD_SND_CMD_DEVCTRL_2G4);
            if (reset) {
                md_send_manufacturer((char *)USBSTR(MD_DONGLE_MANUFACTURER), sizeof(USBSTR(MD_DONGLE_MANUFACTURER)));
                md_send_product((char *)USBSTR(MD_DONGLE_PRODUCT), sizeof(USBSTR(MD_DONGLE_PRODUCT)));
                md_send_vpid(VENDOR_ID, PRODUCT_ID);
                md_send_devctrl(MD_SND_CMD_DEVCTRL_CLEAN);
                md_send_devctrl(MD_SND_CMD_DEVCTRL_PAIR);
            }
            break;

        case DEVS_BT1: case DEVS_BT2: case DEVS_BT3:
        case DEVS_BT4: case DEVS_BT5: {
            /* BT device select command: 0x31 + (devs - DEVS_BT1) */
            md_send_devctrl(MD_SND_CMD_DEVCTRL_BT1 + (devs - DEVS_BT1));
            if (reset) {
                static const char *bt_names[] = {
                    MD_BT1_NAME, MD_BT2_NAME, MD_BT3_NAME,
                    MD_BT4_NAME, MD_BT5_NAME,
                };
                md_send_devctrl(MD_SND_CMD_DEVCTRL_CLEAN);
                md_send_devinfo(bt_names[devs - DEVS_BT1]);
                md_send_devctrl(MD_SND_CMD_DEVCTRL_PAIR);
            }
        } break;

        default:
            break;
    }
}

/* ------------------------------------------------------------------ */
/* Dongle info sends                                                    */
/* ------------------------------------------------------------------ */

void md_send_manufacturer(char *str, uint8_t len) {
    uint8_t sdata[MD_SND_CMD_MANUFACTURER_LEN + 3] = {0};
    if (len > MD_SND_CMD_MANUFACTURER_LEN) return;

    sdata[0] = MD_SND_CMD_MANUFACTURER;
    sdata[1] = len;
    memcpy(&sdata[2], str, len);
    md_calc_check_sum(sdata, len + 2);
    smsg_push(sdata, len + 3);
}

void md_send_product(char *str, uint8_t len) {
    uint8_t sdata[MD_SND_CMD_PRODUCT_LEN + 3] = {0};
    if (len > MD_SND_CMD_PRODUCT_LEN) return;

    sdata[0] = MD_SND_CMD_PRODUCT;
    sdata[1] = len;
    memcpy(&sdata[2], str, len);
    md_calc_check_sum(sdata, len + 2);
    smsg_push(sdata, len + 3);
}

void md_send_vpid(uint16_t vid, uint16_t pid) {
    uint8_t sdata[6] = {0};
    uint32_t vpid = ((uint32_t)pid << 16) | vid;

    sdata[0] = MD_SND_CMD_VPID;
    memcpy(&sdata[1], &vpid, sizeof(vpid));
    md_calc_check_sum(sdata, sizeof(sdata) - 1);
    smsg_push(sdata, sizeof(sdata));
}

void md_send_raw(uint8_t *data, uint8_t length) {
    uint8_t sdata[MD_RAW_SIZE + 4] = {0};
    if (length != MD_RAW_SIZE) return;

    sdata[0] = MD_SND_CMD_RAW;
    sdata[1] = MD_SND_CMD_RAW_IN;
    sdata[2] = length;
    memcpy(&sdata[3], data, length);
    md_calc_check_sum(sdata, sizeof(sdata) - 1);
    smsg_push(sdata, sizeof(sdata));
}
