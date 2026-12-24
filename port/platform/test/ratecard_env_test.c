/* ratecard_env_test: where the start-up self-tests' record and the rate
 * card's file lie (ratecard_env.h): the record in the user folder, so an
 * emptied logs folder leaves it; the card beside the activity file; a
 * record an older version left in the logs removed; without a user folder
 * the record beside the activity file. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "host_fs.h"
#include "ratecard_env.h"

static int failures;

static void is(const char *name, const char *want)
{
    const char *v = getenv(name);
    if (v == NULL || strcmp(v, want) != 0) {
        printf("FAIL: %s is \"%s\", \"%s\" wanted\n", name, v != NULL ? v : "(not set)", want);
        failures++;
    }
}

static void put(const char *path)
{
    FILE *f = fopen(path, "wb");
    if (f != NULL) {
        fputs("x\n", f);
        fclose(f);
    }
}

static int there(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (f != NULL) {
        fclose(f);
    }
    return f != NULL;
}

int main(int argc, char **argv)
{
    char user[600], logs[640], act[700], old[700], card[700], rec[700];
    snprintf(user, sizeof user, "%s/ratecard_env_files", argc > 1 ? argv[1] : ".");
    (void)ico_remove_tree(user);
    (void)ico_mkdir(user);
    snprintf(logs, sizeof logs, "%s/logs", user);
    (void)ico_mkdir(logs);
    snprintf(act, sizeof act, "%s/activity.txt", logs);
    snprintf(old, sizeof old, "%s/checks.txt", logs);
    snprintf(card, sizeof card, "%s/ratecard.txt", logs);
    snprintf(rec, sizeof rec, "%s/checks.txt", user);

    put(old);
    ratecard_env_user_dir(user);
    ratecard_env_begin(act, "v1");
    is("ICO_CHECKS_FILE", rec);
    is("ICO_RATECARD_FILE", card);
    is("ICO_RATECARD_VERSION", "v1");
    if (there(old)) {
        printf("FAIL: the older record is still in the logs folder\n");
        failures++;
    }
    /* the player empties the logs folder between two starts */
    put(rec);
    (void)ico_remove_tree(logs);
    (void)ico_mkdir(logs);
    ratecard_env_begin(act, "v1");
    is("ICO_CHECKS_FILE", rec);
    if (!there(rec)) {
        printf("FAIL: the record went with the logs\n");
        failures++;
    }
    put(old);
    ratecard_env_user_dir(NULL);
    ratecard_env_begin(act, "v1");
    is("ICO_CHECKS_FILE", old);
    if (!there(old)) {
        printf("FAIL: the record without a user folder was removed\n");
        failures++;
    }
    printf("ratecard_env_test: %d failures\n", failures);
    return failures != 0;
}
