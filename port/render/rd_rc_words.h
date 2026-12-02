/* rd_rc_words.h: the words a unit's start line gives for a release
 * candidate's own default (ICO_RC_TOOLS).  In any other build those branches
 * are never taken and the words are not in the program at all:
 * tools/check_rc_text.py refuses them in a release's program (RC_WORDS_MARKS)
 * and checks the sources hold them inside #if ICO_RC_TOOLS alone. */
#ifndef PORT_RENDER_RD_RC_WORDS_H
#define PORT_RENDER_RD_RC_WORDS_H

#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
#define RD_RC_DEFAULT_WORDS "a release candidate's default"
#else
#define RD_RC_DEFAULT_WORDS "the build's default"
#endif

#endif
