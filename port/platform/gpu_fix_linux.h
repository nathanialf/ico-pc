/*
 * port/platform/gpu_fix_linux.h
 *
 * The one-press fix for the graphics chip in ChromeOS's Linux environment
 * (issue 243), offered at the start in a box with two buttons and run only
 * when the player presses the button that names it.
 *
 * Where it applies: gpu_access_linux.h's case ICO_GPU_ACCESS_NO_GROUP and
 * nowhere else: ChromeOS's Linux environment (its marks found), the device
 * node /dev/dri/renderD128 there, and the process refused it because the
 * user is not in the node's group.  ChromeOS makes the Linux user with a
 * fixed list of groups that has no "render" (Chromium
 * chrome/browser/ash/crostini/crostini_manager.cc SetUpBaguetteUser; the
 * image's vm_tools/baguette_image/src/setup_in_guest.sh), and the image
 * gives that user sudo without a password
 * (vm_tools/baguette_image/src/data/etc/sudoers.d/10-no-password: "%sudo
 * ALL=(ALL:ALL) NOPASSWD: ALL").  On an ordinary Linux desktop the case is
 * never this one (no ChromeOS marks), so nothing is offered there.
 *
 * The command is the one the notice has told the player to type since
 * W243: `sudo usermod -aG <group> <user>`, here with the group of the node
 * and the user by name (both from the system's own databases, refused when
 * they hold anything but letters, digits, '_', '-' and '.'), and with
 * sudo's -n: sudo never asks for a password, it fails instead.  Before the
 * box is shown, `sudo -n true` is run: the box offers the button only when
 * that succeeds (sudo without a password).  Otherwise the notice gives the
 * Terminal step as before.  The game never asks for or handles a password.
 *
 * What it does not do: Linux reads a user's groups when the user's session
 * starts, so the group is in force for every program (the game, and the
 * Wayland bridge and the X bridge the window goes through, which run as the
 * same user) only after "Shut down Linux" and a new start.  The box says so
 * after the command succeeded.  A start of the game alone under the group
 * at once (sudo -g, sg or newgrp) was weighed and left out: the bridges
 * would still run without the device (cros-container-guest-tools
 * cros-sommelier/sommelier@.service and sommelier-x@.service hand them
 * /dev/dri/renderD128 when Linux starts), and sg/newgrp need the user
 * listed in the group already (newgrp(1)).
 *
 * Pure over an injected runner (IcoGpuFixRunner), so a test drives every
 * path without running anything; the real runner starts the program with
 * no shell, stdin from /dev/null, its error output kept, and gives up after
 * ICO_GPU_FIX_TIMEOUT_MS.  Linux desktop builds only (ICO_GPU_ACCESS_BUILD).
 */
#ifndef ICO_PLATFORM_GPU_FIX_LINUX_H
#define ICO_PLATFORM_GPU_FIX_LINUX_H

#include <stddef.h>

#include "gpu_access_linux.h"

#define ICO_GPU_FIX_TIMEOUT_MS 10000
#define ICO_GPU_FIX_SUDO "/usr/bin/sudo"
#define ICO_GPU_FIX_USERMOD "/usr/sbin/usermod"

/* Runs argv (argv[0] a full path, NULL-ended) and waits for it: 0 when it
   ran and ended (*status its exit status, 128 + the signal when a signal
   ended it), -1 when it could not be started or was given up on (*status
   -1); err gets its error output's first line, or why it did not run. */
typedef int (*IcoGpuFixRunner)(const char *const argv[], int *status, char *err, size_t errSize);

typedef enum IcoGpuFixOffer {
    ICO_GPU_FIX_NOT_HERE = 0,  /* not the case (or not ChromeOS): nothing offered */
    ICO_GPU_FIX_BAD_NAME,      /* the group or user name not one the line may carry */
    ICO_GPU_FIX_NO_SUDO,       /* no sudo or no usermod in the Linux environment */
    ICO_GPU_FIX_SUDO_PASSWORD, /* `sudo -n true` failed: sudo would ask for a password */
    ICO_GPU_FIX_OFFER,         /* the box offers the button */
    ICO_GPU_FIX_OFFERS
} IcoGpuFixOffer;

typedef enum IcoGpuFixResult {
    ICO_GPU_FIX_NOT_CONFIRMED = 0, /* the player did not press the button: nothing ran */
    ICO_GPU_FIX_NOT_OFFERED,       /* the plan offers nothing: nothing ran */
    ICO_GPU_FIX_DONE,              /* the command ran and ended with status 0 */
    ICO_GPU_FIX_FAILED,            /* it ran and failed, or did not run */
    ICO_GPU_FIX_RESULTS
} IcoGpuFixResult;

typedef struct IcoGpuFixPlan {
    IcoGpuFixOffer offer;
    char group[33];  /* the node's group by name */
    char user[33];   /* the process's user by name */
    char shown[160]; /* the command as the box shows it: "sudo usermod -aG render name" */
    int probeStatus; /* `sudo -n true`'s status (-1 not run or not started) */
    char probeErr[160];
} IcoGpuFixPlan;

/* A name the command may carry: 1..32 of letters, digits, '_', '-', '.',
   not starting with '-'. */
int ico_gpu_fix_name_ok(const char *s);

/* The plan for the facts: whether to offer, and the command.  root is
   where sudo and usermod are looked for ("/" in the game, a fake folder in
   the tests); run is called once with `sudo -n true` when everything else
   holds (NULL: the real runner). */
void ico_gpu_fix_plan(const IcoGpuAccessFacts *f, const char *root, IcoGpuFixRunner run,
                      IcoGpuFixPlan *p);

/* The command's argv for the plan into argv (7 slots): sudo -n usermod -aG
   <group> <user> NULL.  0, or -1 when the plan offers nothing. */
int ico_gpu_fix_argv(const IcoGpuFixPlan *p, const char *argv[7]);

/* Runs the plan's command when, and only when, confirmed is 1 and the plan
   offers it; *status and err as the runner's (status -1, err "" when
   nothing ran). */
IcoGpuFixResult ico_gpu_fix_apply(const IcoGpuFixPlan *p, int confirmed, IcoGpuFixRunner run,
                                  int *status, char *err, size_t errSize);

/* Names for the log. */
const char *ico_gpu_fix_offer_name(IcoGpuFixOffer o);
const char *ico_gpu_fix_result_name(IcoGpuFixResult r);

/* The real runner (fork, execv, wait with the time limit). */
#if ICO_GPU_ACCESS_BUILD
int ico_gpu_fix_run_real(const char *const argv[], int *status, char *err, size_t errSize);
#endif

#endif /* ICO_PLATFORM_GPU_FIX_LINUX_H */
