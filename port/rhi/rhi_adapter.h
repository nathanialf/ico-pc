/* rhi_adapter.h: the backends' shared rules for [video] adapter (rhi.h
 * rhi_set_adapter_wanted) and the device-list log line.  No graphics
 * header: built and tested on every host
 * (port/rhi/test/rhi_adapter_match_test.c). */
#ifndef PORT_RHI_RHI_ADAPTER_H
#define PORT_RHI_RHI_ADAPTER_H

#include <stddef.h>

#include "rhi.h"

/* The index of the first of names[0..n) equal to want byte for byte, -1
 * when none is (or want is NULL or ""); a NULL entry (a device that cannot
 * run the renderer) never matches. */
int rhi_adapter_match(const char *want, const char *const *names, int n);

/* "0 <name> (suitable, score 1065) 1 <name> (unsuitable: <why>)" for
 * list[0..n), into buf (cut at size); the score is left out where it is
 * 0 (a backend without one).  Returns buf. */
char *rhi_adapter_list_text(const RhiAdapterInfo *list, int n, char *buf, size_t size);

/* Whether the pick at index pick of list[0..n) is passed over (issue 243,
 * Automatic preferring a graphics chip on any API: rhi_start_note.h
 * rhi_soft_set_refused): refused is on, the pick was the automatic rule's
 * own (byAuto: not a device the player named) and it is a software
 * renderer.  A list with a graphics chip that can run the renderer never
 * has a software pick by the automatic rule (the chip scores higher), so
 * there it is never passed over; an index outside the list is not. */
bool rhi_adapter_refuse_software(const RhiAdapterInfo *list, int n, int pick, bool byAuto,
                                 bool refused);

#endif /* PORT_RHI_RHI_ADAPTER_H */
