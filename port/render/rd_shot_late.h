/*
 * port/render/rd_shot_late.h
 *
 * The state picture (the pause menu's, rd.h rd_capture_shot) read without a
 * wait: a read-back with a wait of its own, inside the present, held the
 * render thread 77-79 ms at each pause on a Mali-G52 (issue 179) and, over a
 * virtual graphics device with the GPU idle, 989 ms once (issue 243).
 *
 * The present's list copies the presentation box straight into a readback
 * buffer, and the picture is read when that frame slot's fence has been
 * waited for by the replay that reuses it (rd_replay.c, after
 * rd__wait_frame: rd__perf_collect_gpu), as the skin check reads its
 * readbacks (rd_vu_skin_check.c).  No new wait of any kind: the slot's
 * ordinary one.
 * On OpenGL and OpenGL ES a copy into a buffer can wait too, so the box is
 * copied into a texture and the compile thread's context reads that (rhi.h
 * rhi_read_later); every present and replay asks whether it is done.
 * Without that thread (the tools, the tests) the buffer is used.
 *
 * The picture is the presented frame's, so it is the same bytes as the read
 * with a wait (ICO_RD_SHOT_LATE=0, the tests' reference).  A photo
 * (rd_capture_presented) with the shot at one present reads with the wait.
 * A request cancelled is forgotten, one replaced while pending is answered
 * with no picture; the device's end answers a pending one the same way.
 * Lines: "state picture: WxH from the WxH output (the box at X,Y), read at
 * its slot's recycle N pictures later, no wait (M ms after its present)", or
 * "..., read by another thread in N ms, no wait on this one (...)".
 */
#ifndef RD_SHOT_LATE_H
#define RD_SHOT_LATE_H

#include <stdint.h>

/* the replay that reuses frame slot `slot` has waited for its fence (the
   render thread): a state picture copied in that slot's last use is read */
void rd__shot_late_collect(uint32_t slot);

#endif /* RD_SHOT_LATE_H */
