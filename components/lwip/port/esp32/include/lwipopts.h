#ifndef __LWIPOPTS_H__
#define __LWIPOPTS_H__

// ARP Configuration
#define LWIP_ARP 1
#define ETHARP_SUPPORT_STATIC_ENTRIES 1
#define ARP_QUEUEING 0
#define ARP_TABLE_SIZE 20
#define ARP_MAXAGE 600  // ARP timeout 10 minutes

// Disable unnecessary ARP features
#define LWIP_NETIF_LOOPBACK 0
#define LWIP_AUTOIP 0
#define LWIP_DHCP_DOES_ACD 0  // Disable address conflict detection

// Debug options
#define LWIP_DEBUG 1
#define ETHARP_DEBUG LWIP_DBG_OFF
#define NETIF_DEBUG LWIP_DBG_OFF

#endif
