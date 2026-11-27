#ifndef _HGIC_MCAST_TX_PROFILE_H_
#define _HGIC_MCAST_TX_PROFILE_H_

#include <typesdef.h>
#include <lib/skb/skbuff.h>

/* ieee80211_tx_info uses cb[0..7]; reserve cb[8..11] for this handoff. */
#define MCAST_TX_PROFILE_CB_OFFSET 8
#define MCAST_TX_PROFILE_CB_SIZE   4
#define MCAST_TX_PROFILE_CB_MAGIC  0xa7

struct mcast_tx_profile {
    uint8 dscp;
    uint8 tx_bw;
    uint8 tx_mcs;
};

/* Immutable application-owned configuration, linked against the SDK library.
 * The supplied project source validates the X-macro rows and TID at build time.
 * Libraries must be built with profile support before exporting the SDK.
 * Changing rows/TID then requires rebuilding only the customer firmware.
 */
#define MCAST_TX_PROFILE_MAX_COUNT 16
struct mcast_tx_profile_config {
    uint8 count;
    uint8 tid;
    struct mcast_tx_profile profiles[MCAST_TX_PROFILE_MAX_COUNT];
};
extern const struct mcast_tx_profile_config fmac_mcast_tx_profile_config;

void mcast_tx_profile_tag(struct sk_buff *skb);

/*
 * The resolved tuple lives in skb->cb so LMAC can consume it without linking
 * against the UMAC classifier object. Outputs are written only on success.
 */
static inline int32 mcast_tx_profile_get(const struct sk_buff *skb,
                                         uint8 *tx_bw, uint8 *tx_mcs)
{
    const uint8 *meta;

    if (skb == 0 || tx_bw == 0 || tx_mcs == 0) {
        return 0;
    }

    meta = &skb->cb[MCAST_TX_PROFILE_CB_OFFSET];
    if (meta[0] != MCAST_TX_PROFILE_CB_MAGIC ||
        meta[3] != (uint8)(MCAST_TX_PROFILE_CB_MAGIC ^ meta[1] ^ meta[2])) {
        return 0;
    }

    if ((meta[1] != 1 && meta[1] != 2 && meta[1] != 4 && meta[1] != 8) ||
        meta[2] > 7) {
        return 0;
    }

    *tx_bw = meta[1];
    *tx_mcs = meta[2];
    return 1;
}

#endif /* _HGIC_MCAST_TX_PROFILE_H_ */
