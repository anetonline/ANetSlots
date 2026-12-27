/* ANetSlots -- score sharing through the A-Net Score Hub
 * (https://scores.a-net.online), the same hub and protocol PUMPKO and
 * ANetRACE use.
 *
 * The door only appends to data/interbbs-outbox.tsv and reads the cached
 * leaderboards; the network work is done by `anetslots -hub sync`, which the
 * door starts in the background on launch and on exit (a sysop may also run
 * it from cron or the Task Scheduler).  Hub configuration: hub/sync.json. */
#ifndef ANETSLOTS_SCOREHUB_H
#define ANETSLOTS_SCOREHUB_H

#define HUB_GAME     "anetslots"
#define HUB_CHALLENGE   "anetslots-daily"     /* the Daily Challenge: a board for each UTC day */
#define HUB_HUB      "https://scores.a-net.online"
#define HUB_CONFIG   "hub/sync.json"
#define HUB_OUTBOX   "data/interbbs-outbox.tsv"

/* the hub keeps two boards per game; ANetSlots uses them for: */
#define HUB_CAREER   "story"     /* the biggest win ever, for a $100 bet (Player.fair_best) */
#define HUB_BESTDAY  "daily"     /* the same, of a UTC day */

#define HUB_TODAY    "challenge" /* that day's Daily Challenge: the "daily" board of HUB_CHALLENGE */

typedef struct { char bbs[33], player[33]; long score; } HubRow;

int  hub_enabled(void);                                    /* hub/sync.json present */
void hub_queue(const char *player, long score, const char *board);
int  hub_board(const char *board, HubRow *rows, int max, long *age_s);   /* cached copy */
void hub_spawn_sync(void);                                 /* background, never blocks */

/* `-hub enroll "BBS"`, `-hub sync`, `-hub test`; returns the exit code, or -1 if argv isn't one */
int  hub_cli(int argc, char *argv[]);

#endif
