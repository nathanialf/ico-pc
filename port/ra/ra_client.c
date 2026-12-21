/*
 * port/ra/ra_client.c
 *
 * The casual-only RetroAchievements client (ra_client.h, docs/port/RA.md).
 * The rc_client object lives here and nowhere else.
 */
#include "ra_client.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rc_api_request.h"
#include "rc_client.h"
/* the loaded set's memory references (ico_ra_set_address): rcheevos's own
   structures, from the vendored release (src/rc_client_internal.h
   rc_client_t.game, src/rcheevos/rc_internal.h rc_memrefs_t); ico_rcheevos
   is built with none of the RC_CLIENT_SUPPORTS_* switches, and so is this
   file, so the layouts are the same */
#include "rc_client_internal.h"
#include "rcheevos/rc_internal.h"

/* the PlayStation 2's map as rcheevos numbers it
   (src/rcheevos/consoleinfo.c, _rc_memory_regions_playstation2): EE RAM
   0x00000000-0x01FFFFFF at the same EE addresses, the scratchpad
   0x02000000-0x02003FFF at EE 0x70000000 */
#define RA_PS2_RAM_END 0x02000000u
#define RA_PS2_SPR_BEGIN 0x02000000u
#define RA_PS2_SPR_END 0x02004000u
#define RA_PS2_SPR_EE 0x70000000u

struct IcoRaReply {
    rc_client_server_callback_t callback;
    void *callback_data;
};

struct IcoRa {
    rc_client_t *rc;
    IcoRaHost host;
    char ua[ICO_RA_USER_AGENT_MAX];
    IcoRaDoneFn login_done;
    void *login_user;
    IcoRaDoneFn load_done;
    void *load_user;
    unsigned int refused;
    int closing; /* ico_ra_destroy runs: no request is sent any more */
    unsigned int unserved_reads;
    unsigned int unserved_count;
    unsigned int unserved[ICO_RA_UNSERVED_MAX];
    int login_end, load_end;
    /* the load's address check: distinct addresses read while a load runs */
    int counting;
    unsigned int set_count;
    unsigned int set_addr[ICO_RA_SET_ADDRESSES_MAX];
    unsigned char set_bytes[ICO_RA_SET_ADDRESSES_MAX]; /* 1 for a load check's */
    unsigned char set_served[ICO_RA_SET_ADDRESSES_MAX];
    /* the name being signed in, kept out of rcheevos's own lines (the
       sign-in line names it once) */
    char login_name[128];
};

/* --- the User-Agent ------------------------------------------------------ */

static size_t put(char *out, size_t n, size_t at, char c)
{
    if (at + 1 < n) {
        out[at] = c;
    }
    return at + 1;
}

size_t ico_ra_user_agent_format(char *out, size_t n, const char *version, const char *os,
                                const char *clause)
{
    static const char product[] = "ICO-PC/";
    const char *v = (version != NULL && version[0] != '\0') ? version : "0.0.0-dev";
    size_t at = 0;
    const char *p;

    if (out == NULL || n == 0) {
        return 0;
    }
    for (p = product; *p != '\0'; p++) {
        at = put(out, n, at, *p);
    }
    if (v[0] == 'v' || v[0] == 'V') {
        v++;
    }
    for (p = v; *p != '\0'; p++) {
        char c = *p;

        if (c == ' ' || c == '/' || c == '(' || c == ')' || (unsigned char)c < 0x20) {
            c = '-';
        }
        at = put(out, n, at, c);
    }
    if (os != NULL && os[0] != '\0') {
        at = put(out, n, at, ' ');
        at = put(out, n, at, '(');
        for (p = os; *p != '\0'; p++) {
            char c = *p;

            if (c == '(' || c == ')' || (unsigned char)c < 0x20) {
                c = '-';
            }
            at = put(out, n, at, c);
        }
        at = put(out, n, at, ')');
    }
    if (clause != NULL && clause[0] != '\0') {
        at = put(out, n, at, ' ');
        for (p = clause; *p != '\0'; p++) {
            at = put(out, n, at, *p);
        }
    }
    out[at < n ? at : n - 1] = '\0';
    return at;
}

const char *ico_ra_user_agent(const IcoRa *ra)
{
    return ra != NULL ? ra->ua : "";
}

/* --- the casual-only check ----------------------------------------------- */

/* 1 when the '&'-separated fields in [s, end) hold h=<anything but 0> */
static int fields_hardcore(const char *s, const char *end)
{
    while (s < end) {
        const char *amp = memchr(s, '&', (size_t)(end - s));
        const char *f_end = amp != NULL ? amp : end;

        if (f_end - s >= 2 && s[0] == 'h' && s[1] == '=') {
            if (!(f_end - s == 3 && s[2] == '0')) {
                return 1;
            }
        } else if (f_end - s == 1 && s[0] == 'h') {
            return 1; /* a bare h: not 0 */
        }
        s = f_end + 1;
    }
    return 0;
}

int ico_ra_request_is_hardcore(const char *url, const char *post_data)
{
    if (url != NULL) {
        const char *q = strchr(url, '?');

        if (q != NULL) {
            const char *frag = strchr(q + 1, '#');

            if (fields_hardcore(q + 1, frag != NULL ? frag : q + 1 + strlen(q + 1))) {
                return 1;
            }
        }
    }
    if (post_data != NULL && fields_hardcore(post_data, post_data + strlen(post_data))) {
        return 1;
    }
    return 0;
}

unsigned int ico_ra_refused(const IcoRa *ra)
{
    return ra != NULL ? ra->refused : 0;
}

/* --- rc_client's callbacks ------------------------------------------------- */

static void note_unserved(IcoRa *ra, uint32_t address, uint32_t want, uint32_t got)
{
    unsigned int i;

    ra->unserved_reads++;
    for (i = 0; i < ra->unserved_count && i < ICO_RA_UNSERVED_MAX; i++) {
        if (ra->unserved[i] == address) {
            return;
        }
    }
    if (ra->unserved_count < ICO_RA_UNSERVED_MAX) {
        ra->unserved[ra->unserved_count] = address;
        fprintf(stderr,
                "ra: the set reads 0x%08X (%u byte%s, %u served), which the port does not "
                "serve: the achievements that read it stay off (%u such address%s)\n",
                (unsigned)address, (unsigned)want, want == 1 ? "" : "s", (unsigned)got,
                ra->unserved_count + 1, ra->unserved_count == 0 ? "" : "es");
    } else if (ra->unserved_count == ICO_RA_UNSERVED_MAX) {
        fprintf(stderr,
                "ra: more than %u addresses the port does not serve; the rest are counted "
                "only\n",
                (unsigned)ICO_RA_UNSERVED_MAX);
    }
    ra->unserved_count++;
}

static void note_set_address(IcoRa *ra, uint32_t address)
{
    unsigned int i;

    for (i = 0; i < ra->set_count && i < ICO_RA_SET_ADDRESSES_MAX; i++) {
        if (ra->set_addr[i] == address) {
            return;
        }
    }
    if (ra->set_count < ICO_RA_SET_ADDRESSES_MAX) {
        ra->set_addr[ra->set_count] = address;
        ra->set_bytes[ra->set_count] = 1;
        ra->set_served[ra->set_count] = 0; /* read_memory sets it */
    }
    ra->set_count++;
}

/* one byte at rcheevos's address a through the peek function: 0, or -1
   where it serves nothing */
static int peek_byte(const IcoRa *ra, uint32_t a, uint8_t *out)
{
    unsigned int ee;
    unsigned int v = 0;

    if (a < RA_PS2_RAM_END) {
        ee = a;
    } else if (a >= RA_PS2_SPR_BEGIN && a < RA_PS2_SPR_END) {
        ee = RA_PS2_SPR_EE + (a - RA_PS2_SPR_BEGIN);
    } else {
        return -1;
    }
    if (ra->host.peek(ee, 1, &v) != 0) {
        return -1;
    }
    *out = (uint8_t)v;
    return 0;
}

static uint32_t RC_CCONV read_memory(uint32_t address, uint8_t *buffer, uint32_t num_bytes,
                                     rc_client_t *client)
{
    IcoRa *ra = (IcoRa *)rc_client_get_userdata(client);
    uint32_t i;

    if (ra == NULL) {
        return 0;
    }
    if (ra->counting) {
        note_set_address(ra, address);
    }
    for (i = 0; i < num_bytes; i++) {
        if (peek_byte(ra, address + i, &buffer[i]) != 0) {
            break;
        }
    }
    if (ra->counting && i == num_bytes) {
        unsigned int k;

        for (k = 0; k < ra->set_count && k < ICO_RA_SET_ADDRESSES_MAX; k++) {
            if (ra->set_addr[k] == address) {
                ra->set_served[k] = 1;
                break;
            }
        }
    }
    if (i < num_bytes) {
        note_unserved(ra, address, num_bytes, i);
    }
    return i;
}

static void RC_CCONV server_call(const rc_api_request_t *request,
                                 rc_client_server_callback_t callback, void *callback_data,
                                 rc_client_t *client)
{
    IcoRa *ra = (IcoRa *)rc_client_get_userdata(client);
    IcoRaRequest req;
    IcoRaReply *reply;

    if (ra == NULL || ico_ra_request_is_hardcore(request->url, request->post_data)) {
        static const char refused[] = "refused: the port asks for casual mode only";
        rc_api_server_response_t r;

        if (ra != NULL) {
            ra->refused++;
            fprintf(stderr, "ra: a request asked for hardcore and was not sent (%u refused)\n",
                    ra->refused);
        }
        memset(&r, 0, sizeof(r));
        r.body = refused;
        r.body_length = sizeof(refused) - 1;
        r.http_status_code = RC_API_SERVER_RESPONSE_CLIENT_ERROR;
        callback(&r, callback_data);
        return;
    }
    if (ra->closing) {
        /* the scheduled work ico_ra_destroy runs out: answered here as a
           request that failed and is not tried again, never sent */
        static const char closed[] = "the client is closing";
        rc_api_server_response_t r;

        memset(&r, 0, sizeof(r));
        r.body = closed;
        r.body_length = sizeof(closed) - 1;
        r.http_status_code = RC_API_SERVER_RESPONSE_CLIENT_ERROR;
        callback(&r, callback_data);
        return;
    }
    reply = (IcoRaReply *)malloc(sizeof(*reply));
    if (reply == NULL) {
        static const char oom[] = "out of memory";
        rc_api_server_response_t r;

        memset(&r, 0, sizeof(r));
        r.body = oom;
        r.body_length = sizeof(oom) - 1;
        r.http_status_code = RC_API_SERVER_RESPONSE_RETRYABLE_CLIENT_ERROR;
        callback(&r, callback_data);
        return;
    }
    reply->callback = callback;
    reply->callback_data = callback_data;
    req.url = request->url;
    req.post_data = request->post_data;
    req.content_type = request->post_data != NULL ? request->content_type : NULL;
    req.user_agent = ra->ua;
    ra->host.send(ra->host.send_user, &req, reply);
}

void ico_ra_reply(IcoRaReply *reply, int http_status, const char *body, size_t body_len)
{
    rc_api_server_response_t r;

    if (reply == NULL) {
        return;
    }
    memset(&r, 0, sizeof(r));
    r.body = body != NULL ? body : "";
    r.body_length = body != NULL ? body_len : 0;
    r.http_status_code = http_status;
    reply->callback(&r, reply->callback_data);
    free(reply);
}

/* the first of the names in message: its place and length */
static const char *find_name(const char *message, const char *const names[2], size_t *len)
{
    const char *best = NULL;
    int i;

    for (i = 0; i < 2; i++) {
        const char *hit =
            names[i] != NULL && names[i][0] != '\0' ? strstr(message, names[i]) : NULL;

        if (hit != NULL && (best == NULL || hit < best)) {
            best = hit;
            *len = strlen(names[i]);
        }
    }
    return best;
}

static void RC_CCONV log_message(const char *message, const rc_client_t *client)
{
    const IcoRa *ra = (const IcoRa *)rc_client_get_userdata(client);
    const rc_client_user_t *u = rc_client_get_user_info(client);
    const char *names[2];
    size_t nl = 0;
    const char *hit;

    /* rcheevos names the account in its sign-in lines ("Attempting to log
       in <user> (with token)", "<user> logged in successfully"): the
       wrapper's own sign-in line is the one that names it */
    names[0] = ra != NULL ? ra->login_name : NULL;
    names[1] = u != NULL ? u->display_name : NULL;
    hit = find_name(message, names, &nl);
    if (hit != NULL) {
        fprintf(stderr, "ra: rcheevos: %.*sthe account%s\n", (int)(hit - message), message,
                hit + nl);
        return;
    }
    fprintf(stderr, "ra: rcheevos: %s\n", message);
}

static void RC_CCONV event_handler(const rc_client_event_t *event, rc_client_t *client)
{
    IcoRa *ra = (IcoRa *)rc_client_get_userdata(client);
    IcoRaEvent ev;

    if (ra == NULL) {
        return;
    }
    memset(&ev, 0, sizeof(ev));
    switch (event->type) {
    case RC_CLIENT_EVENT_ACHIEVEMENT_TRIGGERED:
        ev.kind = ICO_RA_EV_UNLOCK;
        if (event->achievement != NULL) {
            ev.id = event->achievement->id;
            ev.title = event->achievement->title;
            ev.description = event->achievement->description;
        }
        fprintf(stderr, "ra: achievement %u earned: %s\n", ev.id, ev.title != NULL ? ev.title : "");
        break;
    case RC_CLIENT_EVENT_GAME_COMPLETED:
        ev.kind = ICO_RA_EV_GAME_COMPLETED;
        fprintf(stderr, "ra: every achievement of the game earned\n");
        break;
    case RC_CLIENT_EVENT_SERVER_ERROR:
        ev.kind = ICO_RA_EV_SERVER_ERROR;
        if (event->server_error != NULL) {
            ev.id = event->server_error->related_id;
            ev.title = event->server_error->error_message;
        }
        if (ra->closing) {
            fprintf(stderr,
                    "ra: %s (%u) still waited for the server at the end and was given up, not "
                    "sent again\n",
                    event->server_error != NULL && event->server_error->api != NULL
                        ? event->server_error->api
                        : "a request",
                    ev.id);
            break;
        }
        fprintf(stderr, "ra: the server refused %s (%u): %s\n",
                event->server_error != NULL && event->server_error->api != NULL
                    ? event->server_error->api
                    : "a request",
                ev.id, ev.title != NULL ? ev.title : "");
        break;
    case RC_CLIENT_EVENT_DISCONNECTED:
        ev.kind = ICO_RA_EV_DISCONNECTED;
        fprintf(stderr, "ra: an unlock is waiting for the server\n");
        break;
    case RC_CLIENT_EVENT_RECONNECTED:
        ev.kind = ICO_RA_EV_RECONNECTED;
        fprintf(stderr, "ra: the waiting unlocks went through\n");
        break;
    default:
        return; /* indicators, trackers: nothing shows them yet */
    }
    if (ra->host.event != NULL) {
        ra->host.event(ra->host.event_user, &ev);
    }
}

/* --- the client ------------------------------------------------------------ */

IcoRa *ico_ra_create(const IcoRaHost *host)
{
    IcoRa *ra;
    char clause[64];

    if (host == NULL || host->peek == NULL || host->send == NULL) {
        return NULL;
    }
    ra = (IcoRa *)calloc(1, sizeof(*ra));
    if (ra == NULL) {
        return NULL;
    }
    ra->host = *host;
    ra->rc = rc_client_create(read_memory, server_call);
    if (ra->rc == NULL) {
        free(ra);
        return NULL;
    }
    rc_client_set_userdata(ra->rc, ra);
    /* casual only: rc_client starts in hardcore (rc_client.c rc_client_create) */
    rc_client_set_hardcore_enabled(ra->rc, 0);
    rc_client_set_encore_mode_enabled(ra->rc, 0);
    rc_client_set_unofficial_enabled(ra->rc, 0);
    /* memory is read only inside ico_ra_frame and ico_ra_idle, on the game's
       thread: the load's address check is queued there too */
    rc_client_set_allow_background_memory_reads(ra->rc, 0);
    rc_client_set_event_handler(ra->rc, event_handler);
    rc_client_enable_logging(ra->rc, RC_CLIENT_LOG_LEVEL_INFO, log_message);
    clause[0] = '\0';
    rc_client_get_user_agent_clause(ra->rc, clause, sizeof(clause));
    ico_ra_user_agent_format(ra->ua, sizeof(ra->ua), host->version, host->os, clause);
    fprintf(stderr, "ra: client ready, casual mode only; User-Agent %s\n", ra->ua);
    return ra;
}

/* rc_client_destroy frees neither the work rc_client has scheduled for a
   later rc_client_idle nor what that work holds (rc_client.c: it marks the
   open requests and the load, unloads the game and frees the client;
   state.scheduled_callbacks is not walked): a set's load whose last answer
   came with no frame or idle after it (rc_client_queue_activate_game: the
   load's state with the whole set, as when the queue's last answers arrive
   inside ico_net_destroy), and an unlock that waits for its next try
   (rc_client_award_achievement_callback).  So the load is given up first
   (rc_client_unload_game: the queued work then ends as aborted and reads no
   memory) and each piece of scheduled work is run once with no request sent
   (server_call answers it as failed for good), which is rc_client's own way
   to free it: the load's done function runs with 0, a waiting unlock raises
   ICO_RA_EV_SERVER_ERROR.  What that run schedules again is left alone
   (nothing in this release of rcheevos does). */
void ico_ra_destroy(IcoRa *ra)
{
    rc_client_scheduled_callback_data_t *list;
    unsigned int left = 0;

    if (ra == NULL) {
        return;
    }
    ra->closing = 1;
    ra->counting = 0;
    rc_client_unload_game(ra->rc);
    list = ra->rc->state.scheduled_callbacks;
    ra->rc->state.scheduled_callbacks = NULL;
    while (list != NULL) {
        rc_client_scheduled_callback_data_t *cb = list;

        list = cb->next;
        cb->next = NULL;
        cb->callback(cb, ra->rc, ra->rc->callbacks.get_time_millisecs(ra->rc));
    }
    for (list = ra->rc->state.scheduled_callbacks; list != NULL; list = list->next) {
        left++;
    }
    if (left != 0) {
        fprintf(stderr,
                "ra: %u piece%s of rcheevos's scheduled work came back at the end and %s not "
                "freed\n",
                left, left == 1 ? "" : "s", left == 1 ? "is" : "are");
    }
    rc_client_destroy(ra->rc);
    free(ra);
}

/* a stray hardcore state is put back to casual before any frame runs */
static void keep_casual(IcoRa *ra)
{
    if (rc_client_get_hardcore_enabled(ra->rc)) {
        fprintf(stderr, "ra: hardcore was on; turned off (casual mode only)\n");
        rc_client_set_hardcore_enabled(ra->rc, 0);
    }
}

/* how a sign-in ended (ico_ra_login_end) */
static int login_end_of(int result)
{
    switch (result) {
    case RC_OK:
        return ICO_RA_END_OK;
    case RC_INVALID_CREDENTIALS:
    case RC_EXPIRED_TOKEN:
    case RC_ACCESS_DENIED:
        return ICO_RA_END_REFUSED;
    case RC_NO_RESPONSE:
        return ICO_RA_END_NO_ANSWER;
    default:
        return ICO_RA_END_FAILED;
    }
}

/* how a set's load ended (ico_ra_load_end): an unknown hash ends as "no
   game loaded", "Unknown game" (rc_client.c rc_client_process_resolved_hash) */
static int load_end_of(int result)
{
    switch (result) {
    case RC_OK:
        return ICO_RA_END_OK;
    case RC_NO_GAME_LOADED:
        return ICO_RA_END_UNKNOWN_GAME;
    case RC_NO_RESPONSE:
        return ICO_RA_END_NO_ANSWER;
    default:
        return ICO_RA_END_FAILED;
    }
}

static void RC_CCONV login_done(int result, const char *error, rc_client_t *client, void *userdata)
{
    IcoRa *ra = (IcoRa *)userdata;
    IcoRaDoneFn done = ra->login_done;
    void *user = ra->login_user;

    (void)client;
    ra->login_done = NULL;
    ra->login_user = NULL;
    ra->login_end = login_end_of(result);
    if (result == RC_OK) {
        fprintf(stderr, "ra: signed in as %s\n", ico_ra_user_name(ra));
    } else {
        fprintf(stderr, "ra: sign-in failed: %s\n", error != NULL ? error : rc_error_str(result));
    }
    if (done != NULL) {
        done(user, result == RC_OK,
             result == RC_OK ? NULL : (error != NULL ? error : rc_error_str(result)));
    }
}

int ico_ra_login_password(IcoRa *ra, const char *user, const char *password, IcoRaDoneFn done,
                          void *done_user)
{
    if (ra == NULL) {
        return -1;
    }
    ra->login_done = done;
    ra->login_user = done_user;
    ra->login_end = ICO_RA_END_NONE;
    snprintf(ra->login_name, sizeof(ra->login_name), "%s", user != NULL ? user : "");
    rc_client_begin_login_with_password(ra->rc, user, password, login_done, ra);
    return 0;
}

int ico_ra_login_token(IcoRa *ra, const char *user, const char *token, IcoRaDoneFn done,
                       void *done_user)
{
    if (ra == NULL) {
        return -1;
    }
    ra->login_done = done;
    ra->login_user = done_user;
    ra->login_end = ICO_RA_END_NONE;
    snprintf(ra->login_name, sizeof(ra->login_name), "%s", user != NULL ? user : "");
    rc_client_begin_login_with_token(ra->rc, user, token, login_done, ra);
    return 0;
}

const char *ico_ra_user_name(const IcoRa *ra)
{
    const rc_client_user_t *u = ra != NULL ? rc_client_get_user_info(ra->rc) : NULL;

    return u != NULL ? u->username : NULL;
}

const char *ico_ra_user_token(const IcoRa *ra)
{
    const rc_client_user_t *u = ra != NULL ? rc_client_get_user_info(ra->rc) : NULL;

    return u != NULL ? u->token : NULL;
}

/* the bytes rcheevos reads for a reference of size (an RC_MEMSIZE_*):
   memref.c rc_peek_value through rc_memref_shared_size */
static unsigned int memref_bytes(uint8_t size)
{
    switch (rc_memref_shared_size(size)) {
    case RC_MEMSIZE_16_BITS:
        return 2;
    case RC_MEMSIZE_32_BITS:
        return 4;
    default:
        return 1;
    }
}

/* the loaded set's addresses from rcheevos's memory references (every
   achievement's, leaderboard's and the rich presence's direct reads; reads
   through a pointer are rcheevos's modified references and start from one of
   these), each with the most bytes read there and whether the peek function
   serves them all */
static void list_set(IcoRa *ra)
{
    const rc_memref_list_t *list;
    unsigned int k;

    if (ra->rc == NULL || ra->rc->game == NULL || ra->rc->game->runtime.memrefs == NULL) {
        return;
    }
    ra->set_count = 0;
    for (list = &ra->rc->game->runtime.memrefs->memrefs; list != NULL; list = list->next) {
        const rc_memref_t *m = list->items;
        const rc_memref_t *end = m != NULL ? m + list->count : NULL;

        for (; m != NULL && m < end; m++) {
            const unsigned int bytes = memref_bytes(m->value.size);

            for (k = 0; k < ra->set_count && k < ICO_RA_SET_ADDRESSES_MAX; k++) {
                if (ra->set_addr[k] == m->address) {
                    break;
                }
            }
            if (k < ra->set_count) {
                if (k < ICO_RA_SET_ADDRESSES_MAX && bytes > ra->set_bytes[k]) {
                    ra->set_bytes[k] = (unsigned char)bytes;
                }
                continue;
            }
            if (ra->set_count < ICO_RA_SET_ADDRESSES_MAX) {
                ra->set_addr[ra->set_count] = m->address;
                ra->set_bytes[ra->set_count] = (unsigned char)bytes;
            }
            ra->set_count++;
        }
    }
    for (k = 0; k < ra->set_count && k < ICO_RA_SET_ADDRESSES_MAX; k++) {
        unsigned int b;
        uint8_t v;

        for (b = 0; b < ra->set_bytes[k]; b++) {
            if (peek_byte(ra, ra->set_addr[k] + b, &v) != 0) {
                break;
            }
        }
        ra->set_served[k] = b == ra->set_bytes[k];
    }
}

static void RC_CCONV load_done(int result, const char *error, rc_client_t *client, void *userdata)
{
    IcoRa *ra = (IcoRa *)userdata;
    IcoRaDoneFn done = ra->load_done;
    void *user = ra->load_user;
    const char *why = error != NULL ? error : rc_error_str(result);

    ra->load_done = NULL;
    ra->load_user = NULL;
    ra->counting = 0;
    ra->load_end = load_end_of(result);
    if (result == RC_OK) {
        list_set(ra);
    }
    if (result == RC_OK) {
        const rc_client_game_t *g = rc_client_get_game_info(client);

        fprintf(stderr, "ra: game %u loaded (%s), casual mode\n", g != NULL ? g->id : 0u,
                g != NULL && g->title != NULL ? g->title : "");
    } else {
        fprintf(stderr, "ra: the game's set did not load: %s\n", why);
    }
    if (done != NULL) {
        done(user, result == RC_OK, result == RC_OK ? NULL : why);
    }
}

int ico_ra_load_game(IcoRa *ra, const char *hash, IcoRaDoneFn done, void *done_user)
{
    if (ra == NULL) {
        return -1;
    }
    keep_casual(ra);
    ra->load_done = done;
    ra->load_user = done_user;
    ra->load_end = ICO_RA_END_NONE;
    ra->set_count = 0;
    ra->counting = 1;
    rc_client_begin_load_game(ra->rc, hash, load_done, ra);
    return 0;
}

void ico_ra_unload_game(IcoRa *ra)
{
    if (ra != NULL) {
        ra->counting = 0;
        rc_client_unload_game(ra->rc);
    }
}

void ico_ra_frame(IcoRa *ra)
{
    if (ra != NULL) {
        keep_casual(ra);
        rc_client_do_frame(ra->rc);
    }
}

void ico_ra_idle(IcoRa *ra)
{
    if (ra != NULL) {
        keep_casual(ra);
        rc_client_idle(ra->rc);
    }
}

unsigned int ico_ra_unserved_count(const IcoRa *ra)
{
    return ra != NULL ? ra->unserved_count : 0;
}

unsigned int ico_ra_unserved_address(const IcoRa *ra, unsigned int i)
{
    if (ra == NULL || i >= ra->unserved_count || i >= ICO_RA_UNSERVED_MAX) {
        return 0;
    }
    return ra->unserved[i];
}

unsigned int ico_ra_unserved_reads(const IcoRa *ra)
{
    return ra != NULL ? ra->unserved_reads : 0;
}

size_t ico_ra_progress_size(IcoRa *ra)
{
    return ra != NULL ? rc_client_progress_size(ra->rc) : 0;
}

int ico_ra_login_end(const IcoRa *ra)
{
    return ra != NULL ? ra->login_end : ICO_RA_END_NONE;
}

int ico_ra_load_end(const IcoRa *ra)
{
    return ra != NULL ? ra->load_end : ICO_RA_END_NONE;
}

unsigned int ico_ra_set_addresses(const IcoRa *ra)
{
    return ra != NULL ? ra->set_count : 0;
}

unsigned int ico_ra_game_id(const IcoRa *ra)
{
    const rc_client_game_t *g =
        ra != NULL && rc_client_is_game_loaded(ra->rc) ? rc_client_get_game_info(ra->rc) : NULL;

    return g != NULL ? g->id : 0;
}

void ico_ra_game_counts(const IcoRa *ra, unsigned int *unlocked, unsigned int *total)
{
    rc_client_user_game_summary_t sum;

    memset(&sum, 0, sizeof(sum));
    if (ra != NULL && rc_client_is_game_loaded(ra->rc)) {
        rc_client_get_user_game_summary(ra->rc, &sum);
    }
    if (unlocked != NULL) {
        *unlocked = sum.num_unlocked_achievements;
    }
    if (total != NULL) {
        *total = sum.num_core_achievements;
    }
}

size_t ico_ra_progress_save(IcoRa *ra, void *buf, size_t n)
{
    size_t need = ico_ra_progress_size(ra);

    if (ra == NULL || buf == NULL || need == 0 || need > n) {
        return 0;
    }
    if (rc_client_serialize_progress_sized(ra->rc, (uint8_t *)buf, need) != RC_OK) {
        return 0;
    }
    return need;
}

int ico_ra_progress_load(IcoRa *ra, const void *buf, size_t n)
{
    int r;

    if (ra == NULL || !rc_client_is_game_loaded(ra->rc)) {
        return -1;
    }
    r = rc_client_deserialize_progress_sized(ra->rc, (const uint8_t *)buf, buf != NULL ? n : 0);
    if (r != RC_OK) {
        /* refused bytes: every condition starts over, as with none */
        (void)rc_client_deserialize_progress_sized(ra->rc, NULL, 0);
        return -1;
    }
    return 0;
}

void ico_ra_log_all(IcoRa *ra)
{
    if (ra != NULL) {
        rc_client_enable_logging(ra->rc, RC_CLIENT_LOG_LEVEL_VERBOSE, log_message);
    }
}

unsigned int ico_ra_achievements(IcoRa *ra, IcoRaAchView *out, unsigned int max)
{
    rc_client_achievement_list_t *list;
    unsigned int n = 0;

    if (ra == NULL || out == NULL || max == 0 || !rc_client_is_game_loaded(ra->rc)) {
        return 0;
    }
    list = rc_client_create_achievement_list(ra->rc, RC_CLIENT_ACHIEVEMENT_CATEGORY_CORE,
                                             RC_CLIENT_ACHIEVEMENT_LIST_GROUPING_LOCK_STATE);
    if (list == NULL) {
        return 0;
    }
    for (uint32_t b = 0; b < list->num_buckets && n < max; b++) {
        const rc_client_achievement_bucket_t *bucket = &list->buckets[b];

        for (uint32_t i = 0; i < bucket->num_achievements && n < max; i++) {
            const rc_client_achievement_t *a = bucket->achievements[i];
            IcoRaAchView *v = &out[n++];

            v->id = a->id;
            v->points = a->points;
            v->title = a->title != NULL ? a->title : "";
            v->description = a->description != NULL ? a->description : "";
            /* unlocked on the account in either mode (another client's
               hardcore unlock sets both bits, a casual one the softcore
               bit): unlocked, even where this port does not check it */
            v->state = a->unlocked != 0 ? ICO_RA_ACH_UNLOCKED
                       : bucket->bucket_type == RC_CLIENT_ACHIEVEMENT_BUCKET_UNSUPPORTED
                           ? ICO_RA_ACH_UNSUPPORTED
                           : ICO_RA_ACH_LOCKED;
            v->unlock_time = a->unlocked != 0 ? (long long)a->unlock_time : 0;
        }
    }
    rc_client_destroy_achievement_list(list);
    return n;
}

int ico_ra_set_address(const IcoRa *ra, unsigned int i, unsigned int *address, unsigned int *bytes,
                       int *served)
{
    if (ra == NULL || i >= ra->set_count || i >= ICO_RA_SET_ADDRESSES_MAX) {
        return -1;
    }
    if (address != NULL) {
        *address = ra->set_addr[i];
    }
    if (bytes != NULL) {
        *bytes = ra->set_bytes[i];
    }
    if (served != NULL) {
        *served = ra->set_served[i];
    }
    return 0;
}

void ico_ra_achievement_states(const IcoRa *ra, unsigned int *active, unsigned int *unlocked,
                               unsigned int *off)
{
    unsigned int a = 0, u = 0, o = 0;

    if (ra != NULL && rc_client_is_game_loaded(ra->rc)) {
        rc_client_achievement_list_t *list =
            rc_client_create_achievement_list(ra->rc, RC_CLIENT_ACHIEVEMENT_CATEGORY_CORE,
                                              RC_CLIENT_ACHIEVEMENT_LIST_GROUPING_LOCK_STATE);
        uint32_t b, i;

        for (b = 0; list != NULL && b < list->num_buckets; b++) {
            const rc_client_achievement_bucket_t *bk = &list->buckets[b];

            for (i = 0; i < bk->num_achievements; i++) {
                switch (bk->achievements[i]->state) {
                case RC_CLIENT_ACHIEVEMENT_STATE_ACTIVE:
                    a++;
                    break;
                case RC_CLIENT_ACHIEVEMENT_STATE_UNLOCKED:
                    u++;
                    break;
                case RC_CLIENT_ACHIEVEMENT_STATE_DISABLED:
                    o++;
                    break;
                default:
                    break; /* inactive: not processed yet */
                }
            }
        }
        if (list != NULL) {
            rc_client_destroy_achievement_list(list);
        }
    }
    if (active != NULL) {
        *active = a;
    }
    if (unlocked != NULL) {
        *unlocked = u;
    }
    if (off != NULL) {
        *off = o;
    }
}
