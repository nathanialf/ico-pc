/*
 * port/render/rd_diag179_tool.h
 *
 * Issue 179's test build on the host (rd_diag179_tool.c): rd_replay_tool
 * --diag179 SPEC, in a build of ICO_DIAG179_HOST_TEST alone.
 */
#ifndef ICO_RD_DIAG179_TOOL_H
#define ICO_RD_DIAG179_TOOL_H

#if ICO_DIAG179
struct RdFrame;
/* before rd_init (the live spec's one picture at a time from the start) */
void rd_diag179_tool_prestart(const char *spec);
/* the spec over the loaded frame (stdout lines); 0, or 1 */
int rd_diag179_tool(const struct RdFrame *f, const char *spec);
#endif

#endif /* ICO_RD_DIAG179_TOOL_H */
