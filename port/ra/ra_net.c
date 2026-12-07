/*
 * port/ra/ra_net.c
 *
 * ra_net.h: rc_client's server calls through the network layer's queue.
 */
#include "ra_net.h"

#include <stdio.h>

int ico_ra_net_status(const IcoNetReply *reply)
{
    switch (reply->error) {
    case ICO_NET_OK:
        return reply->status;
    case ICO_NET_E_TRANSPORT:
        return ICO_RA_REPLY_RETRY; /* rcheevos may try again later */
    default:
        /* refused, unavailable, too large, shut down, failed: trying the
           same request again would not help */
        return ICO_RA_REPLY_FAILED;
    }
}

static void net_done(void *userdata, const IcoNetReply *reply)
{
    ico_ra_reply((IcoRaReply *)userdata, ico_ra_net_status(reply), reply->body, reply->body_len);
}

void ico_ra_net_send(void *user, const IcoRaRequest *req, IcoRaReply *reply)
{
    static const char oom[] = "out of memory";

    if (ico_net_submit((IcoNet *)user, req->url, req->post_data, req->content_type, req->user_agent,
                       net_done, reply) != 0) {
        /* not queued: answered here, once */
        ico_ra_reply(reply, ICO_RA_REPLY_RETRY, oom, sizeof(oom) - 1);
    }
}
