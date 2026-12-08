// SPDX-License-Identifier: MIT
// Copyright (c) 2026 nyg

#ifndef BROADCOM_WIFI_H
#define BROADCOM_WIFI_H

#include <stddef.h>
#include <stdint.h>
#include <sys/kpi_mbuf.h>

#ifdef __cplusplus
extern "C" {
#endif

struct ieee80211com;
struct bcm_wifi;

enum bcm_site {
    BCM_SITE_INTERRUPT,
    BCM_SITE_COMMAND,
    BCM_SITE_FLOWS,
    BCM_SITE_OUTPUT,
    BCM_SITE_ENABLE,
    BCM_SITE_LINK,
    BCM_SITE_REQUEST,
    BCM_SITE_IOCTL,
    BCM_SITE_EVENTS,
    BCM_SITE_COUNT,
};

enum bcm_phase {
    BCM_IDLE,
    BCM_WAITING,
    BCM_BUSY,
};

int bcm_bus_command(void *bus, uint32_t command, void *buffer, size_t length, int set);
int bcm_bus_tx_ready(void *bus);
int bcm_bus_transmit(void *bus, mbuf_t m, int priority);
void bcm_bus_close_flows(void *bus);
void bcm_bus_wait_eapol(void *bus);
void bcm_bus_mark(void *bus, int site, int phase);

struct bcm_wifi *bcm_wifi_attach(void *bus);
struct ieee80211com *bcm_wifi_ic(struct bcm_wifi *sc);
void bcm_wifi_stop(struct bcm_wifi *sc);
void bcm_wifi_detach(struct bcm_wifi *sc);
void bcm_wifi_event(struct bcm_wifi *sc, mbuf_t m);
void bcm_wifi_frame(struct bcm_wifi *sc, mbuf_t m);
void bcm_wifi_tx_restart(struct bcm_wifi *sc);

#ifdef __cplusplus
}
#endif

#endif
