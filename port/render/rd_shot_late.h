/*
 * port/render/rd_shot_late.h
 *
 * The state picture (the pause menu's, rd.h rd_capture_shot) read later than
 * its present.  Read inside the present it held the thread that draws 77-79
 * ms at each pause on a Mali-G52 (issue 179); over a virtual graphics device
 * (issue 243) the read was usually some tens of ms and once nearly all of
 * a present of about a second.  Why that one took a second is not known: the
 * GPU was idle, and about 2 s later a swap of about a third of one had no read
 * in it, so the host may have stalled as a whole.  Read later, the picture is no longer what the
 * drawing thread waits in; whether the second goes with it is not proven
 * (rd_present_parts.h names what a long present waited in).
 *
 * The present's list copies the presentation box straight into a readback
 * buffer, and the picture is read when that frame slot's fence has been
 * waited for by the replay that reuses it (rd_replay.c, after
 * rd__wait_frame: rd__perf_collect_gpu), as the skin check reads its
 * readbacks (rd_vu_skin_check.c): no wait of its own, the slot's ordinary
 * one.
 * On OpenGL and OpenGL ES the copy into a buffer is a call the driver can
 * wait in, so the box is copied into a texture and the compile thread's
 * context reads that (rhi.h rhi_read_later); every present and replay asks
 * whether it is done.  Without that thread (the start's line "shaders: no
 * compile thread" says why) the buffer is used and that copy may wait: it is
 * timed, given in the picture's line, and over 50 ms named as a read is.
 *
 * The picture is the presented frame's, so it is the same bytes as the read
 * with a wait (ICO_RD_SHOT_LATE=0, the tests' reference).  A photo
 * (rd_capture_presented) with the shot at one present reads with the wait.
 * A request cancelled is forgotten, one replaced while pending is answered
 * with no picture; the device's end answers a pending one the same way.
 * Lines: "state picture: WxH from the WxH output (the box at X,Y), read at
 * its slot's recycle N pictures later (M ms after its present); on the
 * replaying thread the copy into the buffer A ms and out of it B ms, ...", or
 * "..., read by another thread in N ms, this one drawing meanwhile (...)".
 */
#ifndef RD_SHOT_LATE_H
#define RD_SHOT_LATE_H

#include <stdint.h>

/* the replay that reuses frame slot `slot` has waited for its fence (the
   render thread): a state picture copied in that slot's last use is read */
void rd__shot_late_collect(uint32_t slot);

#endif /* RD_SHOT_LATE_H */
