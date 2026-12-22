/*
 * port/platform/gpu_access_linux.h
 *
 * Whether this Linux process can reach the graphics chip, and if not why
 * (issue 243: on a Chromebook, ChromeOS's Linux environment drew every
 * picture with the processor, Mesa's llvmpipe on Vulkan and OpenGL alike).
 * Read once at the start of every Linux desktop run (window_host.c), one
 * log line with every fact, a short clause in the summary line, and the
 * case that picks the on-screen notice's words when the device in use is a
 * software renderer (port/ui/soft_notice.h).
 *
 * What is read, under a root folder ("/" in the game, a fake folder in the
 * tests):
 *  - ChromeOS's Linux environment: /opt/google/cros-containers (the guest
 *    tools of the container kind) or /dev/.container_token exists; the
 *    newer kind without a container ("Baguette", ChromeOS 147 on):
 *    /etc/profile.d/10-baguette-envs.sh exists;
 *  - every /dev/dri/renderD* and /dev/dri/card* there;
 *  - /dev/dri/renderD128: whether it is a character device, its group id
 *    and the group's name (<root>/etc/group), whether the process can open
 *    it for reading and writing;
 *  - the process's groups (its effective group and getgroups), and whether
 *    the group database lists the user (by the process's user id,
 *    <root>/etc/passwd) in the node's group (as its first group or in the
 *    group's member list) while the process does not hold it: a group
 *    added with usermod that takes effect only once Linux starts again.
 * The calls that need the real system (stat of the node, the open, the
 * process's ids and groups) come through IcoGpuAccessOs, so a test gives
 * its own; the files are read under the root.  Nothing is written.
 *
 * The case: off ChromeOS's Linux environment ICO_GPU_ACCESS_NOT_CROS (the
 * facts are still read and logged); on it, no character device at
 * renderD128 is ICO_GPU_ACCESS_NO_NODE (ChromeOS did not give Linux the
 * chip), a node the process opened is ICO_GPU_ACCESS_OPENABLE, else a node
 * whose group the process does not hold is ICO_GPU_ACCESS_NOT_LIVE when
 * the database lists the user in it and ICO_GPU_ACCESS_NO_GROUP when not,
 * and a node the process cannot open although it holds the group (or the
 * group is not known) is ICO_GPU_ACCESS_DENIED.  Where the process's
 * groups could not be read (getgroups failed) the cause is not guessed:
 * ICO_GPU_ACCESS_GROUPS_UNREAD, never "not in its group".  The real call
 * asks for the count first and reads every group, however many the
 * process holds (a fixed 64 made getgroups fail on a user with more, and
 * the case was then no-group for someone already in the group);
 * the facts keep the first ICO_GPU_ACCESS_MAX_GROUPS for the log line.
 *
 * Linux desktop builds only (CMake: ico_pc on UNIX and not Android or
 * Apple); the declarations hold on every build so callers need no #if,
 * ICO_GPU_ACCESS_BUILD says whether the code is there.
 */
#ifndef ICO_PLATFORM_GPU_ACCESS_LINUX_H
#define ICO_PLATFORM_GPU_ACCESS_LINUX_H

#include <stddef.h>

#if defined(__linux__) && !defined(__ANDROID__)
#define ICO_GPU_ACCESS_BUILD 1
#else
#define ICO_GPU_ACCESS_BUILD 0
#endif

typedef enum IcoGpuAccessCase {
    ICO_GPU_ACCESS_NOT_CROS = 0, /* not ChromeOS's Linux environment */
    ICO_GPU_ACCESS_NO_NODE,      /* ChromeOS's, no /dev/dri/renderD128 */
    ICO_GPU_ACCESS_NO_GROUP,     /* not openable: the user is not in its group */
    ICO_GPU_ACCESS_NOT_LIVE,     /* the group added, Linux not started again */
    ICO_GPU_ACCESS_DENIED,       /* not openable for another reason */
    ICO_GPU_ACCESS_OPENABLE,     /* the process opened it */
    /* not openable, and whether the process holds the node's group could
       not be determined (its groups not read) */
    ICO_GPU_ACCESS_GROUPS_UNREAD,
    ICO_GPU_ACCESS_CASES
} IcoGpuAccessCase;

/* the node the facts are about */
#define ICO_GPU_ACCESS_NODE "/dev/dri/renderD128"
#define ICO_GPU_ACCESS_MAX_GROUPS 64

/* The calls on the real system; each may be NULL in a test (the default
   then: ico_gpu_access_os_real's). */
typedef struct IcoGpuAccessOs {
    /* the node at path: 0 when it exists, *isChar 1 for a character
       device, *gid its group; -1 (errno-style code in *err) when not */
    int (*stat_node)(const char *path, int *isChar, unsigned *gid, int *err);
    /* 0 when path opened for reading and writing (and closed again), else
       the errno of the refusal */
    int (*open_rw)(const char *path);
    /* the process: its user id, effective group and supplementary groups:
       the first max of them into groups, and the count the process holds
       (which may be more than max), -1 when they could not be read */
    unsigned (*uid)(void);
    unsigned (*egid)(void);
    int (*groups)(unsigned *groups, int max);
    /* whether gid is among all the process's supplementary groups: 1, 0,
       or -1 when they could not be read.  NULL: answered from groups()
       (-1 when it read none or the process holds more than it wrote and
       gid is not among those) */
    int (*in_groups)(unsigned gid);
} IcoGpuAccessOs;

typedef struct IcoGpuAccessFacts {
    int cros;           /* ChromeOS's Linux environment */
    int crosNew;        /* its newer kind, without a container */
    char crosWhy[96];   /* the marks found ("" none) */
    char nodes[256];    /* the renderD* and card* names in /dev/dri, sorted ("" none) */
    int driDir;         /* /dev/dri exists */
    int nodeExists;     /* renderD128 exists */
    int nodeChar;       /* and is a character device */
    int nodeErr;        /* stat's error when it does not exist */
    unsigned nodeGid;   /* its group */
    char nodeGroup[64]; /* the group's name ("" not in the database) */
    int opened;         /* opened for reading and writing */
    int openErr;        /* the open's errno when not */
    unsigned uid;       /* the process's user */
    char user[64];      /* its name ("" not in the database) */
    unsigned egid;
    unsigned groups[ICO_GPU_ACCESS_MAX_GROUPS];
    int groupCount; /* those in groups */
    int groupTotal; /* those the process holds, -1 not read */
    int holds;      /* the process holds nodeGid */
    int holdsKnown; /* holds was determined (0: the groups could not be read) */
    int listed;     /* the database lists the user in nodeGid */
    IcoGpuAccessCase kase;
} IcoGpuAccessFacts;

/* The real calls (stat, open with O_RDWR | O_CLOEXEC, getuid, getegid,
   getgroups with a buffer of the count it reports). */
const IcoGpuAccessOs *ico_gpu_access_os_real(void);

/* Reads the facts under root ("/" for the system; a trailing slash or none)
   with os (NULL: the real calls), and sets their case.  Always fills f. */
void ico_gpu_access_read(const char *root, const IcoGpuAccessOs *os, IcoGpuAccessFacts *f);

/* The case's name for the log ("not ChromeOS's Linux environment", ...). */
const char *ico_gpu_access_case_name(IcoGpuAccessCase c);

/* The log line's text (without "ico_pc: graphics device access: "), every
   fact, into out; out is returned. */
const char *ico_gpu_access_text(const IcoGpuAccessFacts *f, char *out, size_t size);

/* The summary's short clause ("ChromeOS Linux (newer kind), renderD128
   not openable, group render not held"; "renderD128 openable" off
   ChromeOS), into out; out is returned. */
const char *ico_gpu_access_summary(const IcoGpuAccessFacts *f, char *out, size_t size);

/* The Mesa and Vulkan loader settings in the environment that pick a
   driver (LIBGL_ALWAYS_SOFTWARE, GALLIUM_DRIVER, MESA_LOADER_DRIVER_OVERRIDE,
   VK_DRIVER_FILES, VK_ICD_FILENAMES, MESA_VK_DEVICE_SELECT: only logged,
   never changed: a setting there is the player's) and the Vulkan drivers
   the loader lists (the .json names under <root>/usr/share/vulkan/icd.d and
   <root>/etc/vulkan/icd.d: virtio_icd.json is ChromeOS's graphics chip
   through Venus, lvp_icd.json the processor's), into out; out returned.
   ico_gpu_access_start writes it as a second line. */
const char *ico_gpu_access_env_text(const char *root, const char *(*getenvFn)(const char *),
                                    char *out, size_t size);

/* ChromeOS's window bridge for Linux (sommelier: the Wayland socket
   wayland-0 by the systemd user unit sommelier@0.service, the X display :0
   by sommelier-x@0.service): 1 when both units' template files,
   sommelier@.service and sommelier-x@.service, are under root in
   usr/lib/systemd/user (where the cros-sommelier package puts them:
   cros-container-guest-tools, cros-sommelier/BUILD), lib/systemd/user or
   etc/systemd/user; else 0.  Only read: nothing is started or stopped.
   For the words of a window system that has stopped answering
   (start_guard.h start_guard_window_step): the Terminal line that restarts
   the bridge is named only where the units are. */
#define ICO_GPU_ACCESS_BRIDGE_WL "sommelier@0.service"
#define ICO_GPU_ACCESS_BRIDGE_X "sommelier-x@0.service"
int ico_gpu_access_bridge_units(const char *root);

/* Whether ChromeOS's Files app hides path from the player: f says ChromeOS's
   Linux environment and a folder of path starts with a dot (~/.local, where
   the user folder is; "." and ".." are none).  The Files app leaves out such
   names until Ctrl + . is pressed (port/ui/settings_dumps.h has the
   sources).  f NULL: 0. */
int ico_gpu_access_files_hidden(const IcoGpuAccessFacts *f, const char *path);

/* The game's own reading: ico_gpu_access_start reads the system's facts
   once ("/", the real calls) and writes the log's two lines; later calls do
   nothing.  ico_gpu_access_current is NULL before it or where the code is
   not built (ICO_GPU_ACCESS_BUILD 0). */
#if ICO_GPU_ACCESS_BUILD
void ico_gpu_access_start(void);
const IcoGpuAccessFacts *ico_gpu_access_current(void);
#else
static inline void ico_gpu_access_start(void) {}

static inline const IcoGpuAccessFacts *ico_gpu_access_current(void)
{
    return NULL;
}
#endif

#endif /* ICO_PLATFORM_GPU_ACCESS_LINUX_H */
