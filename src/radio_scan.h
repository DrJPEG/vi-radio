/* Custom radio music gate (#204).
   The player (src/radio/player/vi_radio.c, scan()) looks for songs directly in radio/ and one level down: every first-level
   folder with songs is a station of its own. The payload only needs to know whether the player would find anything, so it
   looks in the same two places. Root first, so a radio/ with songs in it gives the same answer as before. */
#ifndef VI_PATCH_RADIO_SCAN_H
#define VI_PATCH_RADIO_SCAN_H

#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#define RADIO_SCAN_MAX_SUBDIRS 32   /* player keeps at most 32 station folders (MAXF): stop looking after this many */
#define RADIO_SCAN_MAX_ENTRIES 128  /* hard stop even if radio/ is full of files that are not folders */

static int is_audio(const char *n) {
    const char *d = strrchr(n, '.');
    return d && (!strcasecmp(d, ".mp3") || !strcasecmp(d, ".flac") || !strcasecmp(d, ".wav") || !strcasecmp(d, ".ogg"));
}
static int dir_has_audio(const char *p) {
    DIR *d = opendir(p); struct dirent *e; int r = 0;
    while (d && !r && (e = readdir(d))) if (e->d_name[0] != '.' && is_audio(e->d_name)) r = 1;
    if (d) closedir(d);
    return r;
}
static int dir_has_music(const char *p) {
    if (dir_has_audio(p)) return 1;             /* songs in radio/ itself: unchanged */
    DIR *d = opendir(p);
    if (!d) return 0;
    struct dirent *e; int seen = 0, dirs = 0, r = 0;
    while (!r && (e = readdir(d))) {
        if (e->d_name[0] == '.' || strlen(e->d_name) >= 64) continue;   /* hidden, or a name the player skips too */
        if (++seen > RADIO_SCAN_MAX_ENTRIES) break;                     /* explicit cap: no unbounded walk */
        char q[512]; struct stat st;
        if (snprintf(q, sizeof q, "%s/%s", p, e->d_name) >= (int)sizeof q) continue;
        if (lstat(q, &st) || !S_ISDIR(st.st_mode)) continue;            /* plain files and symlinks are not album folders */
        if (++dirs > RADIO_SCAN_MAX_SUBDIRS) break;                     /* and only this many album folders */
        r = dir_has_audio(q);                                          /* one level only, like the player */
    }
    closedir(d);
    return r;
}

#endif
