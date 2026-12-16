/* lwIP configuration: the pico-examples "common" NO_SYS profile, with a little
 * more send buffer so the ~80-330 KB preview frames stream without stalling. */
#pragma once

#define NO_SYS                      1
#define LWIP_SOCKET                 0
#define LWIP_NETCONN                0
#define MEM_LIBC_MALLOC             0
#define MEM_ALIGNMENT               4
#define MEM_SIZE                    37120   /* room for the copied /audio stream, and the MQTT client with its output ring */
#define MEMP_NUM_TCP_PCB            10
#define MEMP_NUM_TCP_SEG            48
#define MEMP_NUM_ARP_QUEUE          10
#define PBUF_POOL_SIZE              32      /* a whole 16 KB TLS record plus the audio stream */
#define LWIP_ARP                    1
#define LWIP_ETHERNET               1
#define LWIP_ICMP                   1
#define LWIP_RAW                    1
#define TCP_MSS                     1460
#define TCP_WND                     (16 * TCP_MSS)   /* > one 16 KB TLS record, or altcp_tls stalls: it opens the window only as records decrypt */
#define TCP_SND_BUF                 (8 * TCP_MSS)
#define TCP_SND_QUEUELEN            ((4 * (TCP_SND_BUF) + (TCP_MSS - 1)) / (TCP_MSS))
#define LWIP_NETIF_STATUS_CALLBACK  1
#define LWIP_NETIF_LINK_CALLBACK    1
#define LWIP_NETIF_HOSTNAME         1
#define MEM_STATS                   0
#define SYS_STATS                   0
#define MEMP_STATS                  0
#define LINK_STATS                  0
#define LWIP_CHKSUM_ALGORITHM       3
#define LWIP_DHCP                   1
#define LWIP_IPV4                   1
#define LWIP_TCP                    1
#define LWIP_UDP                    1
#define LWIP_DNS                    1
#define LWIP_TCP_KEEPALIVE          1
#define LWIP_NETIF_TX_SINGLE_PBUF   1
#define DHCP_DOES_ARP_CHECK         0
#define LWIP_DHCP_DOES_ACD_CHECK    0
#define LWIP_DEBUG                  0

/* HTTPS to GitHub (over-the-air updates): altcp with mbedTLS (scripts/build_mbedtls.py). */
#define LWIP_ALTCP                  1
#define LWIP_ALTCP_TLS              1
#define LWIP_ALTCP_TLS_MBEDTLS      1
#define ALTCP_MBEDTLS_AUTHMODE      MBEDTLS_SSL_VERIFY_REQUIRED   /* the certificate must check out */

/* MQTT (Home Assistant, src/ha.c): discovery configs are up to ~1.2 KB each, and
 * the state is one message of up to 8192 bytes (HA_STATE_MAX in ha.c). A message
 * larger than the ring is refused by mqtt_publish every time, so the ring holds
 * one full state and its header with room to spare. The ring is part of the
 * client, which comes from MEM_SIZE above. */
#define MQTT_OUTPUT_RINGBUF_SIZE    9216
#define MQTT_VAR_HEADER_BUFFER_LEN  256
#define MQTT_REQ_MAX_IN_FLIGHT      8
#define MEMP_NUM_SYS_TIMEOUT        (LWIP_NUM_SYS_TIMEOUT_INTERNAL + 2)
