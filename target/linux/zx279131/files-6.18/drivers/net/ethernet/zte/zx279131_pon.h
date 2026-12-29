/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef _ZTE_ZX279131_PON_H
#define _ZTE_ZX279131_PON_H

#include <linux/errno.h>
#include <linux/types.h>

struct sk_buff;
struct napi_struct;

typedef bool (*zx279131_pon_lookup_bearer_fn)(u8 *tcont_idx, u16 *gem_id);
typedef void (*zx279131_pon_rx_fn)(const void *data, u32 len, int qidx,
				   u32 w0, u32 w1, u32 w3,
				   struct napi_struct *napi, void *ctx);
typedef void (*zx279131_pon_tx_fn)(struct sk_buff *skb);
typedef void (*zx279131_pon_omci_rx_fn)(const void *data, u32 len,
					u32 w0, u32 w1, u32 w3);

#if IS_ENABLED(CONFIG_ZX279131_ETH)
int zx279131_eth_register_pon_rx(zx279131_pon_rx_fn fn, void *ctx);
int zx279131_eth_register_pon_bearer_lookup(zx279131_pon_lookup_bearer_fn fn);
int zx279131_eth_pon_tx_omci(const u8 *frame, u32 len, u16 gemid);
int zx279131_eth_pon_tx_gem(struct sk_buff *skb, u16 gemid, u8 tcont_slot,
			    u8 prio);
#else
static inline int zx279131_eth_register_pon_rx(zx279131_pon_rx_fn fn, void *ctx)
{
	return -ENODEV;
}

static inline int zx279131_eth_register_pon_bearer_lookup(zx279131_pon_lookup_bearer_fn fn)
{
	return -ENODEV;
}

static inline int zx279131_eth_pon_tx_omci(const u8 *frame, u32 len, u16 gemid)
{
	return -ENODEV;
}

static inline int zx279131_eth_pon_tx_gem(struct sk_buff *skb, u16 gemid,
					  u8 tcont_slot, u8 prio)
{
	return -ENODEV;
}
#endif

int zx279131_pon_register_omci_rx(zx279131_pon_omci_rx_fn fn);
int zx279131_pon_register_tx(zx279131_pon_tx_fn fn);
int zx279131_pon_find_tcont_slot(u16 alloc_id);
int zx279131_pon_first_data_tcont(void);
int zx279131_pon_ensure_tcont(u16 alloc_id);
int zx279131_pon_add_gem(u16 gemid, bool up, bool down);
int zx279131_pon_del_gem(u16 gemid);
bool zx279131_pon_lookup_offload_bearer(u8 *tcont_idx, u16 *gem_id);

#endif /* _ZTE_ZX279131_PON_H */
