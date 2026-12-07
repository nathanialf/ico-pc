/*
 * port/ra/ra_net.h
 *
 * RetroAchievements' requests through the port's network layer
 * (port/net/net.h): the IcoRaHost.send function that hands each request to
 * the queue, and the answers back to rc_client from ico_net_pump.
 *
 *   IcoRaHost host = {.peek = ico_gs_peek, .send = ico_ra_net_send,
 *                     .send_user = net, ...};
 *
 * Call ico_net_pump on the thread that calls ico_ra_frame and ico_ra_idle
 * (before them, once per frame), and destroy in this order:
 * ico_net_destroy(net) first (it answers every request still open while
 * rc_client is there to take the answer), then ico_ra_destroy(ra).
 */
#ifndef ICO_PORT_RA_NET_H
#define ICO_PORT_RA_NET_H

#include "net.h"
#include "ra_client.h"

#ifdef __cplusplus
extern "C" {
#endif

/* IcoRaSendFn: user is the IcoNet */
void ico_ra_net_send(void *user, const IcoRaRequest *req, IcoRaReply *reply);

/* the status ico_ra_reply gets for a reply: the HTTP status, or
   ICO_RA_REPLY_RETRY for no answer (ICO_NET_E_TRANSPORT), or
   ICO_RA_REPLY_FAILED for a request that was not sent or whose answer was
   dropped */
int ico_ra_net_status(const IcoNetReply *reply);

#ifdef __cplusplus
}
#endif

#endif
