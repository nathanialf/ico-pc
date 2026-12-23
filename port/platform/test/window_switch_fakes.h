/*
 * port/platform/test/window_switch_fakes.h: window_switch.c driven by
 * window_soft_test (window_switch_fakes.c).
 */
#ifndef ICO_TEST_WINDOW_SWITCH_FAKES_H
#define ICO_TEST_WINDOW_SWITCH_FAKES_H

/* a start: the renderer it came up with, the build's APIs */
void switch_fake_world(const char *running, int noGles);
/* the next so many renderers do not start */
void switch_fake_fails(int fails);
const char *switch_fake_running(void);
/* the page asks for api (why: settings.h UI_GFX_WHY_), and the pump that
   follows; UI_GFX_SWITCH_ */
int switch_fake(const char *api, int why);
/* the page's Keep */
void switch_fake_keep(void);

/* the test's: the renderer api is up from here */
void switch_fake_reopened(const char *api);

#endif /* ICO_TEST_WINDOW_SWITCH_FAKES_H */
