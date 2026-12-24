/* VI-Radio Payload -- applies VI-Radio patches to Grand Theft Auto VI (PPSA38500 v01.002.001) without PS Patch System.
 *
 * Patches: 60 FPS, First person (R3 + D-pad Right), No Vignette, No depth of field, No Motion Blur, Skip intro logos, Weather fix.
 *
 * Send it BEFORE starting the game (needed for Skip intro logos). 1.6 stays running (until rest mode / power off):
 * at every GTA VI launch it reads vi-radio.txt, checks the original 01.002.001 bytes of every line, writes each patch
 * only if all its lines match (cave code first, the jump into it last) and reads it back. A patch already in place is
 * left alone; anything else is skipped and logged. Sending it again only shows "already running".
 * Log: /data/vi-radio/radio.log
 *
 * 60 FPS here does not need 120 Hz forced: the game's own frame-rate setters are set to 60 (RVA 0x3f73e51, 0x40d2be1),
 * plus the frame-time floor fix. Research: HSgod's ps5-fpsunlocker-gta6 (offsets and how the cap works).
 * Code writes go through the game's page tables and the kernel direct map (code pages are not writable otherwise).
 */
#include <dirent.h>
#include <signal.h>
#include <stddef.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <unistd.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <sys/syscall.h>
#include <sys/types.h>
#include <sys/user.h>
#include <sys/mman.h>
#include <ps5/kernel.h>
#include <ps5/klog.h>
#ifdef PRIVATE
#include "patches_private.h"
#else
#include "patches.h"
#endif
#include "label_text.h"
#include "sig_values.h"
#include "sig_table.h"
#include "text_store.h"

/* Default VI icon (128x128 RGBA) for Custom radio wheel; used when folder cover is missing.
   Generated from icon/custom-icon-flat.rgba; formerly in src/ri_icon.h (deleted in P3 item 6). */
static const unsigned char RI_ICON_RGBA[65536] = {
  59,86,100,255,73,91,100,255,95,100,100,255,99,100,100,255,87,96,100,255,93,98,100,255,99,100,100,255,97,100,100,255,
  95,99,100,255,90,99,100,255,91,100,100,255,90,96,99,255,73,88,99,255,66,88,99,255,91,99,100,255,99,100,100,255,
  100,100,100,255,100,100,100,255,96,99,100,255,86,96,100,255,86,96,100,255,80,92,100,255,77,95,100,255,52,78,98,255,
  36,72,100,255,36,73,100,255,36,73,100,255,35,72,100,255,33,71,100,255,33,71,100,255,31,71,100,255,31,70,100,255,
  31,70,100,255,31,69,100,255,29,69,100,255,29,69,100,255,28,68,100,255,27,68,100,255,26,68,101,255,26,68,101,255,
  26,67,101,255,25,67,101,255,26,68,102,255,28,70,104,255,30,72,106,255,32,74,108,255,34,75,110,255,36,77,111,255,
  38,79,113,255,39,80,114,255,40,81,114,255,40,81,112,255,41,80,110,255,61,98,126,255,94,126,146,255,140,154,163,255,
  176,181,182,255,192,196,197,255,202,207,211,255,196,208,217,255,214,224,229,255,215,228,234,255,234,238,239,255,245,243,243,255,
  245,243,243,255,242,240,240,255,236,235,235,255,230,230,230,255,219,220,223,255,210,211,212,255,197,198,198,255,182,182,181,255,
  166,166,165,255,147,147,147,255,126,127,127,255,107,110,111,255,104,110,112,255,109,115,116,255,112,115,115,255,110,113,113,255,
  103,108,111,255,110,110,110,255,108,108,108,255,107,107,107,255,105,105,105,255,92,100,103,255,43,72,98,255,38,72,100,255,
  48,77,99,255,46,74,97,255,26,66,95,255,16,62,97,255,15,62,99,255,15,60,99,255,15,60,99,255,15,60,98,255,
  15,60,99,255,14,59,98,255,14,59,96,255,14,60,95,255,14,60,95,255,13,60,95,255,13,60,98,255,14,61,99,255,
  12,59,98,255,11,59,99,255,11,59,99,255,11,59,99,255,11,58,98,255,11,58,98,255,11,58,100,255,11,58,100,255,
  11,58,98,255,11,57,97,255,10,56,98,255,11,56,99,255,11,57,99,255,11,57,99,255,10,58,99,255,10,57,98,255,
  10,57,98,255,9,56,98,255,9,56,98,255,9,56,98,255,9,55,98,255,9,56,97,255,9,56,97,255,9,56,97,255,
  49,82,100,255,54,85,100,255,65,89,100,255,66,89,100,255,57,83,100,255,71,91,100,255,86,98,100,255,75,91,99,255,
  66,87,99,255,65,89,100,255,71,90,100,255,90,98,100,255,100,100,100,255,99,100,100,255,100,100,100,255,100,100,100,255,
  100,100,100,255,100,100,100,255,100,100,100,255,100,100,100,255,100,100,100,255,99,100,100,255,97,100,100,255,77,89,98,255,
  52,77,100,255,46,78,100,255,45,77,100,255,43,75,100,255,40,74,100,255,35,72,100,255,34,71,100,255,33,71,100,255,
  33,71,100,255,33,71,100,255,31,70,100,255,31,70,101,255,30,70,101,255,30,71,102,255,30,70,102,255,30,70,104,255,
  29,70,105,255,30,71,106,255,31,73,107,255,32,75,109,255,34,78,112,255,36,80,114,255,38,81,115,255,38,80,111,255,
  55,94,122,255,88,126,152,255,119,156,180,255,148,186,211,255,173,213,237,255,186,220,242,255,206,229,243,255,241,244,244,255,
  245,245,245,255,242,243,243,255,239,240,242,255,240,241,243,255,243,243,243,255,238,241,242,255,243,242,242,255,244,242,241,255,
  242,240,239,255,241,240,239,255,240,239,240,255,235,239,241,255,224,237,243,255,244,244,245,255,246,245,245,255,246,245,243,255,
  245,244,245,255,245,245,246,255,226,238,243,255,195,218,234,255,160,189,204,255,137,166,178,255,114,142,152,255,88,108,122,255,
  76,95,109,255,110,114,115,255,111,114,114,255,97,107,112,255,100,108,110,255,98,106,108,255,67,91,105,255,31,71,101,255,
  26,65,100,255,34,71,97,255,27,66,98,255,20,62,100,255,18,62,100,255,16,61,99,255,16,62,99,255,16,61,100,255,
  16,61,99,255,16,62,99,255,17,62,96,255,41,76,95,255,61,86,98,255,40,72,92,255,26,66,97,255,15,61,97,255,
  13,61,99,255,13,60,99,255,12,60,99,255,12,60,99,255,12,60,99,255,12,60,99,255,12,60,99,255,12,59,99,255,
  11,59,99,255,11,59,99,255,11,58,98,255,11,59,99,255,11,58,100,255,12,59,100,255,11,59,99,255,11,58,98,255,
  11,58,98,255,11,57,98,255,11,57,98,255,11,58,98,255,11,57,98,255,11,57,97,255,11,57,97,255,11,58,98,255,
  46,80,100,255,47,82,100,255,50,80,100,255,49,80,100,255,48,80,100,255,50,81,100,255,55,86,100,255,56,85,100,255,
  54,83,100,255,53,82,100,255,55,81,100,255,85,96,100,255,100,100,100,255,100,100,100,255,100,100,100,255,96,99,100,255,
  92,98,100,255,96,100,100,255,99,100,100,255,87,97,100,255,78,94,100,255,75,93,100,255,94,99,100,255,97,100,100,255,
  78,95,100,255,68,88,100,255,57,81,100,255,54,79,100,255,53,80,100,255,45,76,100,255,38,72,99,255,34,72,100,255,
  33,72,100,255,33,72,100,255,33,72,101,255,33,72,101,255,31,71,102,255,33,72,103,255,28,63,91,255,31,70,101,255,33,74,107,255,
  34,76,110,255,35,78,112,255,37,81,115,255,38,82,114,255,41,82,113,255,76,115,143,255,117,156,181,255,159,199,222,255,
  177,218,242,255,179,220,242,255,177,219,241,255,175,218,241,255,176,219,239,255,193,222,239,255,223,237,242,255,237,237,237,255,
  232,232,231,255,223,225,225,255,206,214,218,255,208,212,214,255,216,215,215,255,216,215,215,255,215,215,215,255,214,213,213,255,
  212,211,211,255,202,211,213,255,189,209,214,255,180,205,215,255,176,206,215,255,209,216,218,255,221,220,221,255,224,228,229,255,
  220,234,238,255,217,235,242,255,195,225,239,255,188,221,240,255,187,224,241,255,187,224,242,255,188,223,242,255,194,221,242,255,
  178,202,220,255,156,172,179,255,102,128,141,255,57,86,112,255,60,92,114,255,68,95,114,255,78,101,112,255,60,91,109,255,
  66,87,103,255,94,103,106,255,90,99,104,255,52,79,98,255,21,65,100,255,18,64,100,255,17,64,100,255,19,62,98,255,
  17,63,100,255,18,63,100,255,38,74,97,255,96,100,100,255,100,100,100,255,99,100,100,255,73,94,100,255,25,67,96,255,
  13,62,100,255,14,61,99,255,13,62,98,255,14,61,99,255,13,60,97,255,13,60,99,255,13,61,99,255,14,60,100,255,
  13,60,99,255,13,60,98,255,12,60,98,255,12,60,98,255,12,60,100,255,12,59,100,255,11,59,99,255,12,60,100,255,
  12,59,100,255,12,59,99,255,13,58,100,255,13,58,100,255,11,59,99,255,12,59,99,255,12,60,99,255,12,59,99,255,
  44,79,100,255,44,80,100,255,46,79,100,255,47,80,100,255,48,80,100,255,47,81,100,255,49,81,100,255,49,82,100,255,
  49,81,100,255,48,80,100,255,56,81,100,255,85,96,100,255,99,100,100,255,98,100,100,255,86,95,100,255,68,85,99,255,
  62,84,100,255,64,86,99,255,66,89,100,255,62,86,100,255,55,80,100,255,55,80,100,255,56,80,99,255,60,85,100,255,
  70,87,100,255,96,100,100,255,84,95,100,255,74,92,100,255,65,86,100,255,50,78,100,255,35,65,89,255,31,67,92,255,
  33,71,98,255,35,75,102,255,33,76,102,255,33,69,96,255,19,38,57,255,11,34,57,255,34,74,102,255,38,81,113,255,
  38,83,115,255,40,82,112,255,79,119,146,255,129,169,192,255,172,214,237,255,179,222,243,255,178,221,242,255,182,223,243,255,
  181,222,241,255,181,222,241,255,175,214,231,255,155,195,213,255,154,193,209,255,166,198,210,255,180,201,206,255,208,207,207,255,
  211,210,210,255,192,206,209,255,183,203,211,255,195,213,216,255,214,218,218,255,214,217,217,255,188,209,215,255,190,211,215,255,
  187,210,216,255,167,202,215,255,162,202,215,255,164,203,218,255,168,205,219,255,178,210,217,255,195,212,215,255,169,199,211,255,
  155,192,207,255,155,192,207,255,159,195,210,255,165,199,214,255,170,204,219,255,184,215,230,255,204,230,242,255,215,232,240,255,
  205,227,238,255,202,226,239,255,187,220,239,255,178,214,236,255,137,169,191,255,88,121,145,255,55,90,111,255,93,110,115,255,
  114,114,114,255,111,111,111,255,108,109,109,255,93,104,106,255,48,79,99,255,51,81,97,255,75,91,101,255,79,91,101,255,
  40,74,98,255,24,65,98,255,28,68,96,255,84,96,99,255,100,100,100,255,100,100,100,255,73,90,98,255,29,67,97,255,
  16,63,100,255,15,63,100,255,15,63,99,255,14,63,98,255,14,62,99,255,14,62,100,255,14,62,100,255,14,62,100,255,
  14,61,100,255,14,60,97,255,14,61,97,255,14,60,98,255,14,60,100,255,14,61,100,255,14,61,100,255,13,60,99,255,
  13,60,99,255,13,60,99,255,13,59,100,255,13,59,100,255,12,60,100,255,13,60,100,255,14,60,98,255,16,60,97,255,
  44,79,100,255,45,79,100,255,45,79,100,255,47,81,100,255,48,82,100,255,48,82,100,255,48,81,100,255,49,81,100,255,
  49,81,100,255,50,83,100,255,55,84,100,255,73,93,100,255,79,94,100,255,71,90,100,255,61,83,100,255,57,82,100,255,
  53,82,100,255,51,81,100,255,51,82,100,255,51,81,100,255,51,80,100,255,50,79,100,255,47,78,100,255,49,80,100,255,
  76,92,100,255,99,100,100,255,100,100,100,255,100,100,100,255,97,100,100,255,81,96,100,255,60,84,101,255,41,73,98,255,32,67,92,255,
  30,66,90,255,30,68,91,255,17,42,64,255,1,7,25,255,32,59,81,255,26,67,91,255,25,68,93,255,55,96,120,255,
  118,157,179,255,171,212,232,255,182,223,244,255,182,224,244,255,182,223,243,255,184,225,243,255,174,215,233,255,161,202,219,255,
  150,192,209,255,145,188,204,255,154,195,210,255,160,200,214,255,163,203,216,255,175,207,216,255,191,210,213,255,218,216,216,255,
  210,216,216,255,188,209,217,255,188,209,216,255,179,204,212,255,182,208,214,255,186,210,214,255,176,211,216,255,167,201,215,255,
  165,204,212,255,164,205,217,255,158,204,216,255,159,204,217,255,160,203,217,255,171,206,216,255,192,216,217,255,165,204,215,255,
  151,195,211,255,150,195,211,255,148,191,207,255,148,191,205,255,156,196,210,255,168,200,210,255,187,204,208,255,210,212,213,255,
  214,218,221,255,223,231,235,255,190,218,235,255,180,216,236,255,182,217,237,255,186,222,241,255,177,211,228,255,166,176,179,255,
  127,127,127,255,113,113,113,255,99,107,113,255,84,99,110,255,105,108,109,255,106,107,107,255,105,105,105,255,103,103,103,255,
  100,102,102,255,55,82,98,255,28,68,98,255,47,75,97,255,94,99,100,255,100,100,100,255,92,99,100,255,52,82,99,255,
  25,66,99,255,19,63,99,255,17,64,100,255,17,63,99,255,16,63,98,255,16,63,99,255,16,62,98,255,17,63,98,255,
  17,64,100,255,18,65,100,255,20,64,100,255,20,66,100,255,20,67,100,255,17,64,99,255,17,62,98,255,16,61,97,255,
  15,61,98,255,15,61,97,255,15,60,97,255,15,61,97,255,14,61,96,255,15,61,96,255,32,69,98,255,49,80,100,255,
  44,79,100,255,44,79,100,255,45,79,100,255,47,81,100,255,48,82,100,255,48,82,100,255,49,81,100,255,49,82,100,255,
  51,83,100,255,53,84,100,255,56,85,100,255,61,87,100,255,62,87,100,255,58,85,100,255,55,84,100,255,54,84,100,255,
  52,83,100,255,52,83,100,255,53,84,100,255,52,82,100,255,49,81,100,255,48,80,100,255,47,79,100,255,47,79,100,255,
  56,84,100,255,86,98,100,255,101,101,101,255,101,101,101,255,102,102,102,255,94,103,104,255,66,92,106,255,58,91,107,255,
  55,90,111,255,28,49,65,255,24,43,59,255,84,117,137,255,161,197,215,255,190,227,245,255,187,225,243,255,188,226,243,255,
  186,222,238,255,170,206,220,255,159,197,208,255,158,197,209,255,163,203,217,255,163,203,217,255,163,203,216,255,163,203,216,255,
  166,206,218,255,172,212,223,255,179,214,226,255,191,218,229,255,219,230,230,255,207,229,231,255,210,228,231,255,204,228,229,255,
  192,219,223,255,190,219,224,255,196,225,231,255,194,225,233,255,189,223,233,255,189,223,234,255,184,221,234,255,178,219,234,255,
  171,218,234,255,169,218,234,255,172,220,235,255,171,220,235,255,172,221,235,255,171,221,235,255,172,220,234,255,171,218,233,255,
  167,215,230,255,170,218,232,255,172,218,231,255,172,218,230,255,171,216,228,255,172,213,226,255,189,218,224,255,220,221,221,255,
  221,219,219,255,201,213,217,255,170,202,214,255,168,203,217,255,160,197,209,255,160,196,209,255,176,206,220,255,231,237,240,255,
  242,243,244,255,242,243,245,255,241,243,246,255,212,215,217,255,146,147,148,255,112,111,111,255,106,114,115,255,88,101,111,255,
  94,104,108,255,103,105,106,255,104,104,104,255,102,102,102,255,100,101,101,255,99,100,101,255,100,100,100,255,100,100,100,255,
  86,96,100,255,71,91,99,255,42,76,99,255,30,68,100,255,28,68,99,255,73,90,99,255,100,100,100,255,98,100,100,255,
  51,80,99,255,22,67,99,255,23,66,100,255,21,65,100,255,21,66,100,255,20,65,100,255,20,65,100,255,21,65,100,255,
  21,66,100,255,20,65,100,255,19,65,100,255,20,65,100,255,22,64,100,255,27,67,98,255,66,85,99,255,97,100,100,255,
  48,82,100,255,47,81,100,255,48,81,100,255,49,81,100,255,50,83,100,255,51,83,100,255,51,83,100,255,51,82,100,255,
  51,82,100,255,51,82,100,255,50,82,100,255,50,82,100,255,50,83,100,255,50,82,100,255,49,81,100,255,48,80,100,255,
  49,82,100,255,54,84,100,255,57,86,100,255,54,83,100,255,50,82,100,255,48,80,100,255,48,80,100,255,48,80,100,255,
  50,80,100,255,80,95,101,255,100,102,102,255,103,103,103,255,105,105,105,255,94,105,108,255,67,92,111,255,62,93,114,255,
  56,90,112,255,93,123,141,255,179,204,214,255,205,232,244,255,192,228,242,255,190,228,243,255,182,218,233,255,162,198,212,255,
  155,193,206,255,162,202,215,255,165,206,216,255,167,206,217,255,168,207,219,255,169,209,221,255,172,211,224,255,175,215,227,255,
  179,220,230,255,179,221,232,255,180,222,233,255,177,215,229,255,176,214,226,255,177,217,230,255,177,219,231,255,185,222,231,255,
  188,221,228,255,188,221,228,255,191,223,231,255,193,226,235,255,194,227,236,255,191,225,237,255,183,222,236,255,169,213,229,255,
  160,207,223,255,170,218,232,255,173,222,236,255,173,220,236,255,178,222,237,255,178,222,236,255,175,221,235,255,174,220,235,255,
  170,216,235,255,167,215,232,255,173,220,235,255,175,221,237,255,200,233,237,255,208,233,236,255,181,222,234,255,171,216,234,255,
  171,217,236,255,166,216,235,255,159,210,232,255,162,213,234,255,163,215,234,255,163,210,232,255,175,218,230,255,
  163,212,229,255,158,208,228,255,151,202,228,255,145,196,221,255,161,207,230,255,169,215,236,255,168,216,236,255,173,219,236,255,
  175,219,237,255,177,221,238,255,181,224,238,255,195,227,238,255,202,228,238,255,195,225,237,255,185,223,236,255,182,222,234,255,
  193,224,230,255,216,226,226,255,222,221,220,255,217,214,213,255,214,211,210,255,205,201,200,255,212,208,207,255,238,234,233,255,
  243,240,239,255,245,244,243,255,227,225,225,255,141,140,140,255,114,114,114,255,113,113,113,255,109,109,109,255,101,105,106,255,
  96,102,104,255,101,102,102,255,94,100,101,255,60,83,98,255,53,78,98,255,54,81,97,255,56,80,96,255,65,80,96,255,
  88,94,100,255,97,99,100,255,100,100,100,255,100,100,100,255,100,100,100,255,100,100,100,255,100,100,100,255,100,100,100,255,
  98,99,100,255,99,100,100,255,97,100,100,255,55,80,97,255,48,80,98,255,45,77,98,255,66,88,100,255,95,99,100,255,
  54,84,100,255,53,84,100,255,52,83,100,255,52,83,100,255,51,83,100,255,50,83,100,255,49,82,100,255,48,81,100,255,
  46,80,100,255,46,80,100,255,46,80,100,255,44,79,100,255,44,79,100,255,43,80,100,255,43,80,100,255,43,79,100,255,
  44,79,100,255,46,80,100,255,47,79,100,255,49,80,101,255,47,80,101,255,48,82,102,255,50,84,104,255,52,88,107,255,
  56,93,110,255,58,94,115,255,63,96,114,255,136,167,182,255,199,232,243,255,193,229,239,255,195,231,239,255,179,209,218,255,
  163,195,202,255,192,211,212,255,214,215,215,255,214,218,217,255,226,223,223,255,227,227,226,255,207,228,228,255,190,225,232,255,
  185,225,234,255,175,222,233,255,169,216,229,255,170,216,232,255,159,212,232,255,154,209,230,255,147,205,226,255,153,208,229,255,
  156,208,228,255,153,205,224,255,151,203,222,255,162,211,228,255,161,209,228,255,162,211,230,255,165,215,234,255,172,220,237,255,
  172,220,236,255,174,220,236,255,175,222,237,255,179,223,238,255,178,222,238,255,178,222,238,255,174,220,237,255,171,216,237,255,
  166,214,236,255,163,213,236,255,164,213,235,255,167,215,236,255,166,215,236,255,163,216,235,255,154,209,229,255,154,202,226,255,
  163,211,229,255,164,213,235,255,157,208,232,255,158,209,233,255,160,211,234,255,158,207,231,255,167,211,233,255,174,215,236,255,
  200,227,236,255,205,230,237,255,207,230,236,255,204,227,236,255,199,224,235,255,197,225,235,255,190,223,235,255,203,230,236,255,
  221,235,235,255,233,233,232,255,229,226,225,255,223,220,219,255,214,211,210,255,211,207,206,255,214,209,208,255,205,200,199,255,
  219,216,215,255,243,240,240,255,245,244,243,255,227,225,225,255,123,122,122,255,115,115,115,255,110,110,110,255,106,106,106,255,
  103,103,103,255,102,102,102,255,101,101,101,255,100,100,100,255,100,100,100,255,100,100,100,255,100,100,100,255,100,100,100,255,
  100,100,100,255,100,100,100,255,100,100,100,255,100,100,100,255,100,100,100,255,100,100,100,255,100,100,100,255,100,100,100,255,
  51,82,100,255,51,82,100,255,51,83,100,255,49,82,100,255,47,82,100,255,46,82,100,255,46,81,100,255,47,81,100,255,
  49,83,100,255,48,82,100,255,45,79,100,255,42,79,100,255,42,79,100,255,42,79,100,255,42,79,100,255,42,79,100,255,
  43,78,100,255,50,81,101,255,61,88,102,255,73,96,103,255,81,97,105,255,66,94,109,255,57,92,113,255,57,93,113,255,
  110,140,153,255,204,233,241,255,209,238,246,255,204,234,241,255,188,217,222,255,169,202,207,255,179,211,215,255,172,211,214,255,
  178,218,220,255,187,221,221,255,188,223,223,255,187,229,229,255,183,230,231,255,186,226,231,255,187,226,232,255,183,225,233,255,
  175,220,231,255,168,219,231,255,168,219,233,255,160,213,231,255,146,207,228,255,143,204,226,255,141,202,224,255,145,203,224,255,
  159,213,232,255,157,212,232,255,156,210,231,255,161,215,234,255,156,211,232,255,154,205,230,255,157,207,232,255,162,213,235,255,
  163,214,235,255,212,231,235,255,228,234,234,255,220,235,235,255,202,230,235,255,177,217,234,255,158,207,234,255,152,205,232,255,
  154,205,233,255,142,200,232,255,146,202,231,255,151,203,231,255,154,205,232,255,165,214,235,255,184,220,235,255,172,203,219,255,
  168,200,216,255,188,211,223,255,202,229,237,255,190,221,237,255,209,227,236,255,232,235,235,255,238,236,235,255,239,236,236,255,
  238,235,234,255,238,235,235,255,237,234,233,255,236,232,231,255,238,235,234,255,237,234,233,255,238,234,233,255,237,234,233,255,
  238,234,233,255,237,233,232,255,237,233,233,255,237,234,233,255,236,232,231,255,229,225,224,255,220,216,216,255,208,204,205,255,221,218,219,255,
  235,232,236,255,234,232,239,255,143,144,151,255,104,108,115,255,98,104,110,255,93,99,105,255,88,94,99,255,81,88,95,255,
  54,62,72,255,8,19,35,255,4,15,35,255,2,9,27,255,2,8,27,255,17,27,46,255,23,34,50,255,26,38,56,255,
  83,97,100,255,82,98,100,255,82,98,100,255,79,96,100,255,74,93,100,255,71,94,100,255,70,94,100,255,70,94,101,255,
  72,95,103,255,75,97,105,255,79,102,109,255,84,107,115,255,100,119,128,255,213,229,238,255,221,235,240,255,217,231,234,255,
  191,208,210,255,198,219,220,255,198,223,222,255,196,222,221,255,213,235,235,255,214,238,237,255,220,240,240,255,222,242,242,255,
  223,242,242,255,206,235,235,255,204,235,235,255,198,233,232,255,197,233,233,255,198,234,233,255,199,233,232,255,201,234,233,255,
  202,234,233,255,203,233,232,255,206,232,232,255,214,232,231,255,219,233,233,255,229,234,233,255,230,234,233,255,237,234,233,255,
  237,234,233,255,238,234,233,255,237,233,233,255,237,233,232,255,237,234,233,255,237,234,233,255,237,233,232,255,235,233,232,255,
  207,233,232,255,203,231,231,255,229,231,230,255,237,233,233,255,237,234,233,255,237,233,233,255,237,234,233,255,237,234,233,255,
};

/* Block mapper log (from common.c) */
void blocklog_open(void);
void blg(const char *fmt, ...);

/* From common.c: initialise common.c's phys_rw for the block mapper */
int phys_rw_init(pid_t pid);

/* From block_mapper.c: set a region RWX with a short retry backoff. */
int bm_protect_rwx(pid_t pid, uint64_t addr, uint64_t len);

/* Standalone Custom Radio build: the in-game menu machinery is dormant until Phase 8. */
#ifndef RADIO_MENU
#define RADIO_MENU 0
#endif

#define VERSION   "1.9.1"
#define GAME_VERSION "01.002.001"   /* signature table / live checks */
#define DIR_      "/data/vi-radio"
#define LOGDIR_   "/data/vi-radio"   /* our log only; stock VI-Patch keeps /data/vi-patch/payload.log */
#define TITLE     "PPSA38500"
#define LOCK_PORT 47993   /* standalone: 47991 = stock VI-Patch, 47992 = pssroff.elf */

typedef struct { char pad[45]; char msg[3075]; } notify_t;
int sceKernelSendNotificationRequest(int, notify_t *, size_t, int);
int sceKernelGetAppInfo(pid_t pid, void *info);

static FILE *g_log;
static void lg(const char *fmt, ...) {
    char b[1024]; va_list ap; va_start(ap, fmt); vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
    if (g_log) { fprintf(g_log, "%s\n", b); fflush(g_log); }
    klog_printf("[vi-radio] %s\n", b);
}
static void notify(const char *fmt, ...) {
    notify_t n; va_list ap; memset(&n, 0, sizeof n);
    strcpy(n.msg, "VI-Radio: ");
    va_start(ap, fmt); vsnprintf(n.msg + strlen(n.msg), 2000, fmt, ap); va_end(ap);
    lg("NOTE %s", n.msg);
    sceKernelSendNotificationRequest(0, &n, sizeof n, 0);
}

/* ------------------------------------------------------------ game process */
static int title_of(pid_t pid, char out[16]) {
    uint8_t info[0x100]; size_t i, k;
    memset(info, 0, sizeof info);
    if (sceKernelGetAppInfo(pid, info)) return -1;
    for (i = 0; i + 9 <= sizeof info; i++) {
        for (k = 0; k < 9; k++) {
            uint8_t c = info[i + k];
            if (k < 4 ? (c < 'A' || c > 'Z') : (c < '0' || c > '9')) break;
        }
        if (k == 9) { memcpy(out, info + i, 9); out[9] = 0; return 0; }
    }
    return -1;
}
static pid_t find_gta(void) {
    int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_PROC, 0};
    size_t sz = 0; uint8_t *buf, *p; pid_t found = -1; char tid[16];
    if (sysctl(mib, 4, NULL, &sz, NULL, 0) || !(buf = malloc(sz))) return -1;
    if (sysctl(mib, 4, buf, &sz, NULL, 0)) { free(buf); return -1; }
    for (p = buf; p < buf + sz;) {
        struct kinfo_proc *ki = (struct kinfo_proc *)p;
        if (ki->ki_structsize <= 0) break;
        p += ki->ki_structsize;
        if (ki->ki_pid <= 0 || strncmp(ki->ki_comm, "eboot.bin", 9)) continue;
        if (!title_of(ki->ki_pid, tid) && !strcmp(tid, TITLE)) { found = ki->ki_pid; break; }
    }
    free(buf);
    return found;
}
static uint64_t eboot_base(pid_t pid) {
    uint32_t h;
    if (kernel_dynlib_handle(pid, "eboot.bin", &h)) return 0;
    intptr_t b = kernel_dynlib_mapbase_addr(pid, h);
    return b > 0 ? (uint64_t)b : 0;
}

/* ------------------------------------------------------------ physical memory access (page walk + direct map) */
static uint64_t g_dmap, g_cr3;
static uint64_t proc_cr3(pid_t pid) {
    intptr_t proc = kernel_get_proc(pid);
    if (!proc || !KERNEL_OFFSET_VMSPACE_VM_PMAP) return 0;
    uint64_t vms = (uint64_t)kernel_getlong(proc + KERNEL_OFFSET_PROC_P_VMSPACE);
    uint64_t d[2];
    if (!vms || kernel_copyout((intptr_t)(vms + KERNEL_OFFSET_VMSPACE_VM_PMAP + 32), d, sizeof d)) return 0;
    g_dmap = d[0] - d[1];
    return d[1];
}
static uint64_t v2p(uint64_t va, uint64_t *lim) {
    uint64_t e = g_cr3 & 0x000ffffffffff000ull;
    for (int sh = 39; sh >= 12; sh -= 9) {
        e = (uint64_t)kernel_getlong((intptr_t)(g_dmap + e + ((va >> sh) & 0x1ff) * 8));
        if (!(e & 1)) return (uint64_t)-1;
        if ((e & 0x80) || sh == 12) {
            e &= (1ull << 52) - (1ull << sh);
            e |= va & ((1ull << sh) - 1);
            if (lim) *lim = (e | ((1ull << sh) - 1)) + 1;
            return e;
        }
        e &= 0x000ffffffffff000ull;
    }
    return (uint64_t)-1;
}
static int phys_rw(uint64_t va, void *buf, size_t len, int wr) {
    uint8_t *p = buf;
    while (len) {
        uint64_t lim = 0, pa = v2p(va, &lim);
        if (pa == (uint64_t)-1) return -1;
        size_t c = (size_t)(lim - pa); if (c > len) c = len;
        if (!c || lim <= pa) return -1;                       /* odd page entry: never loop forever */
        int r = wr ? kernel_copyin(p, (intptr_t)(g_dmap + pa), c) : kernel_copyout((intptr_t)(g_dmap + pa), p, c);
        if (r) return -1;
        va += c; p += c; len -= c;
    }
    return 0;
}

/* text_store read callback: reads live game memory via phys_rw (base = 0x400000).
   The text_store module uses module-relative RVAs; the callback receives base + rva. */
static int ri_ts_read(void *ctx, uint64_t va, void *buf, size_t len) {
    (void)ctx;
    return phys_rw(va, buf, len, 0);
}

/* ------------------------------------------------------------ R0 signature layer */
/* Runtime side: parse the embedded (or /data/vi-radio/sigs/) fact table, read each
   check.<rva> from the live game and gate on the pass share. Addresses are
   module-relative; base is the eboot map base. A drift/parse failure disables the
   radio path so nothing is written at addresses of another game version. */
static sig_table g_sig_tab;
static int g_sig_state = SIG_STATE_NONE;   /* 0 none, 1 ok, 2 drift, 3 parse */
static int g_sig_checks, g_sig_passed;
static int sig_read_game(void *ctx, uint64_t va, void *buf, size_t len) { (void)ctx; return phys_rw(va, buf, len, 0); }
static void sig_log_line(const char *line) { lg("%s", line); }
static char *sig_read_file(const char *path) {
    FILE *f = fopen(path, "rb"); long n; char *b;
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) || (n = ftell(f)) <= 0 || n > 262144 || fseek(f, 0, SEEK_SET)) { fclose(f); return NULL; }
    b = malloc((size_t)n + 1);
    if (!b || fread(b, 1, (size_t)n, f) != (size_t)n) { free(b); fclose(f); return NULL; }
    b[n] = 0; fclose(f); return b;
}
static void sig_load(uint64_t base) {
    const char *path = DIR_ "/sigs/" TITLE "-" GAME_VERSION ".txt";
    char *disk = sig_read_file(path);
    const char *text = SIG_TABLE_TEXT;
    if (disk) text = disk;
    sig_result res;
    sig_table_init(&g_sig_tab);
    if (sig_values_parse(text, &g_sig_tab, sig_log_line)) {
        g_sig_state = SIG_STATE_PARSE; g_sig_checks = g_sig_passed = 0;
        if (disk) lg("sig: table %s: parse failed: radio disabled", path);
        else lg("sig: table in the payload: parse failed: radio disabled");
        if (disk) free(disk);
        return;
    }
    if (disk && !g_sig_tab.nchecks) {
        g_sig_state = SIG_STATE_PARSE; g_sig_checks = g_sig_passed = 0;
        lg("sig: table %s has no checks: refused (radio disabled)", path);
        free(disk);
        return;
    }
    if (disk) lg("sig: table %s: %d facts, %d checks", path, g_sig_tab.nfacts, g_sig_tab.nchecks);
    else lg("sig: table in the payload: %d facts, %d checks", g_sig_tab.nfacts, g_sig_tab.nchecks);
    sig_values_eval(&g_sig_tab, base, sig_read_game, NULL, &res, sig_log_line);
    g_sig_state = res.state; g_sig_checks = res.checks; g_sig_passed = res.passed;
    if (disk) free(disk);
}

/* ------------------------------------------------------------ config: /data/vi-radio/vi-radio.txt */
#define CFG DIR_ "/vi-radio.txt"
static int g_on[32];
/* Standalone: only the Custom radio group (gCRG) may ever be applied, regardless of what vi-radio.txt says.
   All other patches are dead in this build. */
static void radio_only_config(int n) {
    for (int i = 0; i < n; i++) {
        const struct pgroup *g = &GROUPS[i];
        int wanted = (g->l == gCRG) ? 1 : 0;
        g_on[i] = wanted;   /* radio patches only; nothing else */
    }
}
static void load_config(int n) {
    for (int i = 0; i < n; i++) g_on[i] = GROUPS[i].def;
    FILE *f = fopen(CFG, "r");
    if (!f) {
        f = fopen(CFG, "w");
        if (f) {
            fprintf(f, "# VI-Patch Payload " VERSION ": 1 = on, 0 = off. Edit over FTP; it is read again\n"
                       "# every time GTA VI starts (the payload stays running until rest mode / power off).\n"
                       "# 1080p = render at 1080p instead of 1440p (use with 60 FPS for a steadier frame rate).\n"
                       "# 40 FPS needs 120 Hz output (the 120 Hz switch does it; on a 60 Hz TV it gives 20).\n"
                       "# Use 60 FPS OR 40 FPS, not both.\n"
                       "# 120 Hz = the payload switches the video output to 120 Hz itself (no PS Patch System needed; the display must support it).\n"
                       "# First person: R3 + D-pad Right. No clothing: R3 + D-pad Down. Freecam: R3 + D-pad Left.\n"
                       "# Radio: L3 + D-pad Right/Left = next/previous song on Custom.\n"
                       "# Gyro aim: VI-Radio tab > Camera > Gyro Aim (hold L2 on foot, turn the controller); more in gyro.txt.\n"
                       "# Radio: music in /data/vi-radio/radio or USB:/radio plays on the Custom station of the radio wheel.\n"
                       "\n\n");
            for (int i = 0; i < n; i++) fprintf(f, "%s=%d\n", GROUPS[i].name, GROUPS[i].def);
            fclose(f);
        }
        lg("no config: wrote defaults to " CFG);
        return;
    }
    char b[256]; int seen[32] = {0}, lastnl = 1;
    while (fgets(b, sizeof b, f)) {
        size_t bl = strlen(b); lastnl = bl && b[bl - 1] == '\n';
        char *eq = strchr(b, '=');
        if (b[0] == '#' || !eq) continue;
        *eq = 0;
        char *k = b, *e = eq - 1;
        while (*k == ' ' || *k == '\t') k++;
        while (e >= k && (*e == ' ' || *e == '\t')) *e-- = 0;
        int i;
        if (!strcasecmp(k, "No Dynamic Gradient")) k = "No Dark Edges";   /* old name from 1.6 test builds */
        for (i = 0; i < n; i++) if (!strcasecmp(k, GROUPS[i].name)) { g_on[i] = atoi(eq + 1) != 0; seen[i] = 1; break; }
        if (i == n) lg("config: unknown patch '%s'", k);
    }
    fclose(f);
    /* a newer payload has patches the file does not list yet: add them with their default */
    for (int i = 0; i < n; i++) {
        if (seen[i]) continue;
        if ((f = fopen(CFG, "a"))) {
            if (!lastnl) { fputc('\n', f); lastnl = 1; }
            fprintf(f, "%s=%d\n", GROUPS[i].name, GROUPS[i].def);
            fclose(f);
        }
        lg("config: added new patch line '%s=%d'", GROUPS[i].name, GROUPS[i].def);
    }
}

/* ------------------------------------------------------------ patching */
static int hexb(const char *h, uint8_t *o, int max) {
    int n = 0; unsigned v;
    while (h[0] && h[1] && n < max && sscanf(h, "%2x", &v) == 1) { o[n++] = (uint8_t)v; h += 2; }
    return n;
}
enum { S_ORIG, S_DONE, S_MIXED, S_FAIL };
static int group_state(uint64_t base, const struct pgroup *g) {
    int orig = 0, done = 0;
    for (int i = 0; i < g->n; i++) {
        static uint8_t cur[2048], o[2048], nw[2048];
        const struct pline *l = &g->l[i];
        hexb(l->orig, o, sizeof o); hexb(l->new_, nw, sizeof nw);
        if (phys_rw(base + l->rva, cur, l->n, 0)) return S_FAIL;
        if (!memcmp(cur, o, l->n)) orig++;
        else if (!memcmp(cur, nw, l->n)) done++;
    }
    return orig == g->n ? S_ORIG : done == g->n ? S_DONE : S_MIXED;
}
static int apply_group(uint64_t base, const struct pgroup *g) {
    for (int i = 0; i < g->n; i++) {           /* table order: caves first, then the jumps into them */
        static uint8_t nw[2048], chk[2048];
        const struct pline *l = &g->l[i];
        hexb(l->new_, nw, sizeof nw);
        if (phys_rw(base + l->rva, nw, l->n, 1) || phys_rw(base + l->rva, chk, l->n, 0) || memcmp(chk, nw, l->n)) {
            lg("  %s: write at rva %x FAILED", g->name, l->rva);
            return -1;
        }
    }
    return 0;
}
/* DIAG: which line of a group is neither the original nor ours (a foreign hook like ps5-fg-ng's text lookup) */
static void log_mixed(uint64_t base, const struct pgroup *g) {
    int nbad = 0;
    for (int i = 0; i < g->n && nbad < 24; i++) {
        static uint8_t cur[2048], o[2048];
        const struct pline *l = &g->l[i];
        hexb(l->orig, o, sizeof o);
        if (phys_rw(base + l->rva, cur, l->n, 0)) { lg("%s: line %d rva %x unreadable", g->name, i, l->rva); continue; }
        if (memcmp(cur, o, l->n)) {
            char a[25], b[25];
            int k; for (k = 0; k < 8 && k < l->n; k++) snprintf(a + 2 * k, 3, "%02x", cur[k]);
            a[2 * k] = 0; for (k = 0; k < 8 && k < l->n; k++) snprintf(b + 2 * k, 3, "%02x", o[k]);
            b[2 * k] = 0;
            lg("%s: line %d rva %x not original: got %s want %s", g->name, i, l->rva, a, b);
            nbad++;
        }
    }
    if (nbad) lg("%s: %d line(s) not original (see above)", g->name, nbad);
}

static int g_cave, g_game, g_mem_t, g_mem_p;   /* g_mem = last value written to the game (0 = none) */
static pid_t g_pid; static uint64_t g_base;

/* TEMPORARY diagnostic sink: text_store ts_diag: lines go into lg(). */
static void ri_ts_diag(const char *line) { lg("%s", line); }

/* ri_find_name_object() now lives next to ri_label(): the fixed object VA (RI_LBL_OBJ) and
   rc_rd() are defined there. It returns the known-good fixed VA directly (v0.2.0-beta path),
   so the text_store walk (ri_ts_read / ts_debug_lookup) is never called on this fast path. */

static int64_t now_ms(void) {
    struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

/* ------------------------------------------------------------ own memory block (src/caves.map zone "own")
   The eboot caves are full, so mods that only the payload installs live in a block mapped into the game right after
   the eboot image: RVA 0xE880000 (nothing is mapped from 0xE7C8000 to 0x10000000), in rel32 reach of every hook site,
   so caves keep their 5-byte jmps. The block is mapped by the Block Mapper (R1): a one-shot bootstrap entered via
   a live wave-player vtable slot-0 swap calls the game's libkernel mmap, then the slot is restored.
   Made once the game has finished starting (own_tick: timecycle modifier table loaded and stable, i.e. main menu).
   A payload sent again while the game runs finds the block and keeps it. */
#define OWN_RVA   0xE880000u
#define OWN_SZ    0x40000u
static int g_own;                             /* 1 = the block is in this game process */
static int g_own_pending;                     /* 1 = not made yet: own_tick waits for the game to finish starting */
static int g_own_try;                         /* own-block mapping attempts so far (this game) */
static int64_t g_own_next_t;                  /* backoff: do not try again before this (ms) */
#define OWN_TRIES 6                           /* the first try and 5 more, 1, 2, 4, 8 and 16 s apart: about 31 s */
static const int own_backoff_ms[OWN_TRIES] = { 1000, 2000, 4000, 8000, 16000, 0 };
/* 1 = block ready, 0 = not (mods in it are skipped), -1 = libkernel not loaded yet (try again) */
static int own_ensure(pid_t pid, uint64_t base) {

    /* phys_rw sanity check: read the wave vtable slot 0 (base + 0xA395598) */
    {
        uint8_t vt_check[8];
        int vt_rc = phys_rw(base + 0xA395598u, vt_check, 8, 0);
        if (vt_rc == 0)
            blg("own_ensure: phys_rw sanity at base+0xA395598 rc=0");
        else
            blg("own_ensure: phys_rw sanity at base+0xA395598 rc=%d (FAIL)", vt_rc);
    }

    uint64_t blk = base + OWN_RVA;
    g_own = 0;

    /* Check if block already exists (via tag at block+0x3F000). */
    char tag[16];
    if (!phys_rw(blk + 0x3F000, tag, 16, 0) &&
        memcmp(tag, "VRBLOCK1", 8) == 0) {
        uint64_t tagged_blk = 0;
        memcpy(&tagged_blk, tag + 8, 8);
        if (tagged_blk == blk) {
            if (bm_protect_rwx(pid, blk, OWN_SZ)) { blg("Own block: existing block %llx not RWX: retry", (unsigned long long)blk); return 0; }
            blg("Own block: already in the game at %llx (RWX)", (unsigned long long)blk);
            return g_own = 1;
        }
    }

    /* Use the Block Mapper to create the block at OWN_RVA (0xE880000). */
    #include "block_mapper.h"
    struct BlockSpec spec;
    if (bm_init_spec(&spec, pid, base)) {
        blg("Own block: bm_init_spec failed");
        return 0;
    }
    /* Override first slot to our desired base (absolute: base + OWN_RVA). */
    spec.slots[0] = base + OWN_RVA;
    uint64_t mapped_blk = 0;
    if (bm_map(&spec, &mapped_blk)) {
        blg("Own block: bm_map failed");
        return 0;
    }
    if (mapped_blk != blk) {
        blg("Own block: mapped at %llx, expected %llx", (unsigned long long)mapped_blk, (unsigned long long)blk);
        return 0;
    }

    /* Touch every page so phys_rw finds them. */
    static uint8_t page[0x4000];
    memset(page, 0, sizeof page);
    int wr = 0;
    for (uint64_t o = 0; o < OWN_SZ; o += sizeof page) wr |= kernel_proc_copyin(pid, page, (intptr_t)(blk + o), sizeof page);
    uint32_t chk = 1;
    int pr = phys_rw(blk + OWN_SZ - 4, &chk, 4, 0);
    blg("Own block: %llx..%llx (RVA %x), touch %d, phys_rw %d", (unsigned long long)blk,
       (unsigned long long)(blk + OWN_SZ), OWN_RVA, wr, pr);
    if (wr || pr || chk) return 0;

    return g_own = 1;
}
static int in_own(const struct pgroup *g) {
    for (int i = 0; i < g->n; i++) if (g->l[i].rva >= OWN_RVA && g->l[i].rva < OWN_RVA + OWN_SZ) return 1;
    return 0;
}

static int row_here(uint32_t rva, uint32_t key) { uint32_t w = 0; return !phys_rw(g_base + rva, &w, 4, 0) && w == key; }

static uint32_t joaat_l(const char *s) { uint32_t h = 0; for (; *s; s++) { h += (uint8_t)*s; h += h << 10; h ^= h >> 6; } h += h << 3; h ^= h >> 11; return h + (h << 15); }

static int64_t g_wx_next = 0;

static uint32_t g_sn_save_set = 0, g_sn_save_cyc = 0; static int64_t g_sn_next = 0;

static int64_t g_rows_t0; static uint32_t g_td0; static float g_wx0;

/* P5: live covers. When the radio wheel is open on Custom, repaint the pixels of the
   texture the game is currently displaying so the cover follows an L3 playlist switch
   without closing the wheel. Guards: min 1000 ms between writes, at most 30 per wheel
   open, pixel pointer re-read immediately before the write, two 16-byte span verification,
   abort on any mismatch, page-clamped <=4 KB writes. A deferred restore puts the displayed
   texture back to its own art after the wheel has faded, so the flip-back is never visible.
   The M1/M2E probes and the single-instance owner guard are gone: not shipped. */
static uint64_t g_m3_shown_grc = 0;        /* grcTexture of the shown picture at last successful repaint */
static int64_t g_m3_last_t = 0;            /* timestamp of last repaint (ms) */
static int g_m3_count = 0;                 /* repaint count this wheel open (cap 30) */
static int g_m3_order = 0;                 /* 0 unknown, -1 RGBA, +1 BGRA */
static int g_m3_aborted = 0;               /* abort this wheel open on verify failure */
static uint8_t g_m3_buf[65536];            /* static 64 KB buffer for staged pixels */
static int g_m3_restore_k = -1;            /* deferred restore: texture index to restore after the wheel fade (-1 = none) */
static int64_t g_m3_restore_t = 0;         /* timestamp of the wheel-close edge that scheduled the deferred restore */

/* Displayed-playlist mapping for the live repaint:
 * g_show_k   = playlist index whose texture is currently DISPLAYED on the wheel (set on wheel open)
 * g_show_art = playlist index whose pixels are currently IN g_fic_tex[g_show_k] (updated on each repaint/restore)
 * g_pub_k    = folder index last published by ip_publish() (the texture the game builds and shows). */
static int g_show_k = -1;
static int g_show_art = -1;
static int g_pub_k = -1;

static int code_is(uint32_t rva, const char *hex) {       /* bytes at rva == hex ? */
    uint8_t want[16], cur[16]; int n = (int)strlen(hex) / 2;
    hexb(hex, want, sizeof want);
    return n <= 16 && !phys_rw(g_base + rva, cur, n, 0) && !memcmp(cur, want, n);
}

static int cfg_index(const char *name) { for (int i = 0; i < (int)(sizeof GROUPS / sizeof GROUPS[0]); i++) if (!strcmp(GROUPS[i].name, name)) return i; return -1; }
static int nocase_n(const char *a, const char *b, size_t n) {   /* no strncasecmp import on the PS5 */
    for (size_t i = 0; i < n; i++) { char x = a[i], y = b[i]; if (x >= 'A' && x <= 'Z') x |= 0x20; if (y >= 'A' && y <= 'Z') y |= 0x20; if (x != y || !x) return 0; }
    return 1;
}
/* rewrite one "name=v" line of vi-radio.txt (the payload's own file; other lines are copied as they are) */
static int cfg_set(const char *name, int v) {
    static char in[16384], out[17000]; size_t n = 0, o = 0; int found = 0;
    FILE *f = fopen(CFG, "r");
    if (f) { n = fread(in, 1, sizeof in - 1, f); fclose(f); }
    in[n] = 0;
    for (char *l = in; *l; ) {
        char *e = strchr(l, '\n'); size_t len = e ? (size_t)(e - l) + 1 : strlen(l);
        char *k = l; while (*k == ' ' || *k == '\t') k++;
        size_t nl = strlen(name);
        if (*k != '#' && nocase_n(k, name, nl)) {
            char *q = k + nl; while (*q == ' ' || *q == '\t') q++;
            if (*q == '=') { o += (size_t)snprintf(out + o, sizeof out - o, "%s=%d\n", name, v); found = 1; l += len; continue; }
        }
        if (o + len < sizeof out) { memcpy(out + o, l, len); o += len; }
        l += len;
    }
    if (!found) { if (o && out[o - 1] != '\n') out[o++] = '\n'; o += (size_t)snprintf(out + o, sizeof out - o, "%s=%d\n", name, v); }
    if (!(f = fopen(CFG, "w"))) return -1;
    fwrite(out, 1, o, f); fclose(f);
    return 0;
}

static float g_mb_save[2];
/* ---- Radio (RADIO-SYSTEM.md sections 6-8, design v2: no skip cave, no silent mode).
   vi-radio-pl.elf (player) is built byte-identical and started as its own process through the loader on 127.0.0.1:9021.
   Patch group "Custom radio" = the retune gate bypass (gate.asm): Custom is tuned without a physical slot, so the game
   plays it silent. Driver (main thread only): once the radio list is stable -> the hidden station unlock (inject mode). */
#include "vi_radio_elf.h"
#define RADIO_DIR DIR_ "/music"
#include "radio_scan.h"             /* #204: root + first-level album folders, same places the player scans */
#include "version.h"
static int music_present(void) {
    if (dir_has_music(RADIO_DIR)) return 1;
    // Fallback: also check old VI-Patch radio directory for backward compatibility
    if (dir_has_music("/data/vi-patch/radio")) return 1;
    for (int u = 0; u < 8; u++) { char p[32]; snprintf(p, sizeof p, "/mnt/usb%d/radio", u); if (dir_has_music(p)) return 1; }
    // Also check USB music subdirectories
    for (int u = 0; u < 8; u++) { char p[32]; snprintf(p, sizeof p, "/mnt/usb%d/music", u); if (dir_has_music(p)) return 1; }
    return 0;
}
static uint32_t fnv32(const unsigned char *b, unsigned n) { uint32_t h = 2166136261u; for (unsigned i = 0; i < n; i++) { h ^= b[i]; h *= 16777619u; } return h; }
static int to_loader(const unsigned char *b, unsigned n, const char *what) {
    int s = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in a; memset(&a, 0, sizeof a); a.sin_family = AF_INET; a.sin_port = htons(9021); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (s < 0 || connect(s, (struct sockaddr *)&a, sizeof a)) { lg("Radio: loader 127.0.0.1:9021 not reachable, %s not started", what); if (s >= 0) close(s); return -1; }
    size_t off = 0;
    while (off < n) { ssize_t k = write(s, b + off, n - off); if (k <= 0) break; off += (size_t)k; }
    close(s);
    lg("Radio: %s sent to the loader (%u of %u bytes, fnv1a32 %08x = the unmodified file, see build output)", what, (unsigned)off, n, fnv32(b, n));
    return off == n ? 0 : -1;
}
static int player_running(void) {           /* our player holds UDP 127.0.0.1:47994 (stock VI-Patch player: 9118) */
    int s = socket(AF_INET, SOCK_DGRAM, 0); if (s < 0) return 0;
    struct sockaddr_in a; memset(&a, 0, sizeof a); a.sin_family = AF_INET; a.sin_port = htons(47994); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    int busy = bind(s, (struct sockaddr *)&a, sizeof a) != 0;
    close(s); return busy;
}
/* Radio Volume row (VI-Radio > Experimental, row 10): 0..10 = 0..100 % of the player's own stream (vi-radio-pl.elf "vol N",
   pkt 5 to its audio service). Not the game or the PS5 system volume. Default 6 (60 %, the player's own default is 70).
   Saved in radiovol.txt; written into radio.txt before the player starts, so it starts at that level with no notification. */
#define RADVOL_FILE DIR_ "/radiovol.txt"
#define RADVOL_DEF  10u
static int g_rv_last = -1;
static uint32_t radvol_saved(void) {
    FILE *m = fopen(RADVOL_FILE, "r"); int s = (int)RADVOL_DEF;
    if (m) { if (fscanf(m, "%d", &s) != 1) s = (int)RADVOL_DEF; fclose(m); }
    return s < 0 || s > 10 ? RADVOL_DEF : (uint32_t)s;
}
static void radvol_save(uint32_t v) { FILE *m = fopen(RADVOL_FILE, "w"); if (m) { fprintf(m, "%u\n", v); fclose(m); } }
static void radio_txt_volume(int pct) {      /* volume= line of the player's radio.txt (other lines kept as they are) */
    char buf[2048], out[2200]; size_t n = 0, o = 0; int done = 0;
    FILE *f = fopen(RADIO_DIR "/radio.txt", "r");
    int had = f != NULL;
    if (f) { n = fread(buf, 1, sizeof buf - 1, f); fclose(f); }
    buf[n] = 0;
    if (!had) {                              /* same text the player writes when the file is missing, our volume */
        o = (size_t)snprintf(out, sizeof out, "# VI-Radio radio. Put music (mp3 / flac / wav / ogg) in /data/vi-radio/music/ or /data/vi-patch/radio/ or USB:/radio/ or USB:/music/\n"
            "# mode=car: only in vehicles (pauses on foot), mode=always: everywhere\nmode=car\nshuffle=1\nvolume=%d\n"
            "# autostart=1: play right away; 0: wait for Radio -> On in the VI-Radio tab\nautostart=0\n", pct);
    } else {
        for (char *l = buf; *l && o < sizeof out - 64;) {
            char *e = strchr(l, '\n'); size_t len = e ? (size_t)(e - l) + 1 : strlen(l);
            if (!strncmp(l, "volume=", 7)) { o += (size_t)snprintf(out + o, sizeof out - o, "volume=%d\n", pct); done = 1; }
            else { memcpy(out + o, l, len); o += len; }
            l += len;
        }
        if (!done) o += (size_t)snprintf(out + o, sizeof out - o, "%svolume=%d\n", (o && out[o - 1] != '\n') ? "\n" : "", pct);
    }
    if ((f = fopen(RADIO_DIR "/radio.txt", "w"))) { fwrite(out, 1, o, f); fclose(f); }
}
/* Custom radio is ON when the payload is loaded and the R0 signature gate passed; no config toggle. */
static int radio_wanted(void) { return g_sig_state != SIG_STATE_DRIFT && g_sig_state != SIG_STATE_PARSE; }  /* R0: drift/parse disables the radio path */
static void player_start(void) {
    if (!radio_wanted()) { lg("Radio: Custom radio is off (signature drift or config): player not started"); return; }
    mkdir(RADIO_DIR, 0777);
    if (player_running()) { lg("Radio: player already running"); return; }
    if (!music_present()) { lg("Radio: no music in " RADIO_DIR " or /data/vi-patch/radio or USB:/radio/ or USB:/music/, player not started"); return; }
    radio_txt_volume((int)radvol_saved() * 10);
    to_loader(vi_radio_elf, vi_radio_elf_len, "vi-radio-pl.elf (player, starts Off)");
}
static void player_cmd(const char *cmd);
/* game start: "stop" to the running player (it leaves its loop on C_STOP and its main returns = the process ends, lock
   port 47994 free), wait up to 2 s, then start the embedded player again: it rescans /data/vi-radio/radio + USB:/radio
   (new songs / USB sticks) and starts paused. */
static void player_restart(void) {
    if (player_running()) {
        player_cmd("stop");
        int64_t t = now_ms();
        while (player_running() && now_ms() - t < 2000) usleep(50000);
        lg("Radio: player %s after stop (%lld ms)", player_running() ? "STILL running" : "ended", (long long)(now_ms() - t));
    }
    player_start();
}
static void player_cmd(const char *cmd) {   /* UDP 127.0.0.1:47995 (stock VI-Patch player: 9112) */
    int s = socket(AF_INET, SOCK_DGRAM, 0); if (s < 0) return;
    struct sockaddr_in a; memset(&a, 0, sizeof a); a.sin_family = AF_INET; a.sin_port = htons(47995); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    sendto(s, cmd, strlen(cmd), 0, (struct sockaddr *)&a, sizeof a); close(s);
}
static void radvol_tick(void) {
    if (!g_game || !row_here(OWNTOG_TITLE_10, joaat_l("vip_radio_vol"))) { g_rv_last = -1; return; }
    uint32_t v = 0;
    if (g_rv_last < 0) {                      /* first sight this launch: the saved value into the row */
        v = radvol_saved();
        if (phys_rw(g_base + OWNTOG_VAL_10, &v, 4, 1)) return;
        g_rv_last = (int)v; lg("Radio Volume row: restored %u (%u %%)", v, v * 10);
        return;
    }
    if (phys_rw(g_base + OWNTOG_VAL_10, &v, 4, 0)) return;
    if (v > 10) { v = 10; phys_rw(g_base + OWNTOG_VAL_10, &v, 4, 1); }
    if ((int)v == g_rv_last) return;
    g_rv_last = (int)v; radvol_save(v); radio_txt_volume((int)v * 10);
    char c[16]; snprintf(c, sizeof c, "vol %u", v * 10);
    int run = player_running();
    if (run) player_cmd(c);                   /* the player shows its own "volume N" notification */
    else notify("Radio volume %u%%", v * 10);
    lg("Radio Volume row: set %u (%u %%)%s", v, v * 10, run ? ", sent to the player" : ", player not running (radio.txt only)");
}
static int rc_rd(uint64_t a, void *v, size_t n) { return kernel_proc_copyout(g_pid, (intptr_t)a, v, n); }
static int rc_wr(uint64_t a, const void *v, size_t n) {
    uint8_t chk[0x18];
    if (kernel_proc_copyin(g_pid, (void *)v, (intptr_t)a, n)) return -1;
    if (n <= sizeof chk && (rc_rd(a, chk, n) || memcmp(chk, v, n))) return -2;
    return 0;
}
static int g_rc_state, g_rc_stable, g_rc_play; static uint64_t g_rc_obj;
static int ri_wanted(void); static void ri_unlock(uint64_t obj); static void fic_load(void);   /* folders in Custom, defined below */
static int ip_npics(void); static const uint8_t *fic_pixels(int k); static int tex_dims_ok(uint64_t t, int want128);  /* P5 live covers: forward declarations for m3_repaint */
static void rc_tick(void) {
    if (!radio_wanted()) return;
    if (g_own_pending) return;               /* its caves live in the own memory block: made first */
    if (!g_own) { if (g_rc_state >= 0) { lg("Radio: own memory block not in the game: Custom radio off this game"); g_rc_state = -1; } return; }
    if (g_rc_state < 0) return;
    uint64_t obj = 0; uint32_t count = 0, wheel = 0; uint64_t ped = 0;
    rc_rd(g_base + 0xDCEC6C0u, &obj, 8);
    if (obj) { rc_rd(obj + 0x840, &count, 4); rc_rd(obj + 0x964, &wheel, 4); }
    if (g_rc_state == 2) {                   /* re-run when the radio list was rebuilt without Custom */
        if (obj && count == 141 && wheel == 22) { lg("Radio: radio list rebuilt without Custom: setting it up again"); g_rc_state = 0; g_rc_stable = 0; }
        return;
    }
    if (g_rc_state == 0) {                   /* wait: radio list built and stable for 10 s (read only) */
        rc_rd(g_base + 0xDCDBCB0u, &ped, 8);
        /* inject mode: a game where Custom (the hidden station) is already unlocked has 23 wheel stations */
        if (!obj || count != 141 || (wheel != 22 && !(wheel == 23 && ri_wanted())) || !ped || obj != g_rc_obj) { g_rc_obj = obj; g_rc_stable = 0; return; }
        if (++g_rc_stable < 10) return;
        if (!music_present()) { lg("Radio: no music, Custom station not added"); g_rc_state = -1; return; }
        if (ri_wanted()) { lg("Radio: radio list stable (141 / 22): inject mode, hidden station unlock (no clone)"); ri_unlock(obj); g_rc_state = 2; g_rc_play = 0; return; }
        lg("Radio: clone mode retired: set no tv.txt in RADIO_DIR (inject) to enable Custom radio"); g_rc_state = -1;
        return;
    }
}
/* Radio combo (user 2026-12-01): while our music plays (D3 true), L3 + D-pad Right = next song, L3 + D-pad Left = previous
   song. Pad 0 = eboot + 0xE063630, held bits u32 +0x30: L3 0x200, Right 0x2000, Left 0x8000 (GYRO.md, console-verified).
   Polled every 50 ms by game_loop while playing; acts on the press edge. Read only. */
#define PAD0_HELD 0xE063660u
static uint32_t g_pad_last;
/* R2 / L2 with the radio wheel open on Custom = next / previous song (the wheel's own L1 / R1 change station). From
   lowbit's viradio (PR #122, live-checked there): pad held R2 0x2, L2 0x1. Radio wheel open (issue #139, by lowbit, PR #174:
   the weapon wheel and slow-motion abilities set the same slow time bit 0x04 of 0xADB71AC, so R2 / L2 / L3 acted there
   too): bit 0x04 AND the radio wheel's own station callback is registered on the radio (radio_wheel_open, below). Custom
   highlighted: the wheel's newest entry is Custom's (wheel_custom_entry, below); and the radio is tuned to it:
   [radio+0xF68] == Custom, radio on (+0x1008 == 1) with a playing emitter (+0xF90), game not paused (0xADB71AD == 0).
   Press edge only; R2 / L2 (gas / brake in cars) do nothing outside that. Game-audio Custom only. */
#define RVA_TIMEFLAGS 0xADB71ACu
/* Radio wheel open (lowbit, PR #174, console 2026-12-04). Scripts register station callbacks on the radio with native
   0x6ACC3C0: radio object +0xD78 is their list (+0x10 u32 capacity, +0x14 u32 count, +0x18 entries), an entry is
   {vtable, +0x8 i32 kind (1), +0xC u32 script thread, +0x10 u32 function handle, +0x14 i32 registration id}. The radio
   wheel's script registers its callback in the frame the wheel opens and removes it in the frame it closes (all tabs,
   cars and on foot); none in the weapon wheel, the phone, the pause menu or the map. The entry must be the wheel's: its
   function handle (0x80000000 | heap << 28 | index << 4 | type, resolved like the game's 0x45A2A70: the heap's context is
   one of the three at 0xABC28B8 with +0x17E8 == heap, its handle table of that type {u64 base, u32 capacity, u32 stride}
   at +0x15A8 + type * 0x40, the slot's low 56 bits point to the object) names a script delegate: +0x8 type descriptor
   0xA2AD150, +0x10 0, +0x18 u32 function reference = 0x0010A92E for the radio wheel. The registration id is remembered
   while the wheel stays open. Read only; any read that fails or does not fit = not the radio wheel. */
#define RO_CALLBACKS  0xD88u                  /* radio object: station callback list, {u32 capacity, u32 count, u64 entries} */
#define RW_CB_VT      0xA2EE5A8u              /* vtable of a callback entry */
#define RW_CB_FN      0x0010A92Eu             /* function reference of the radio wheel script's station callback */
#define SCR_HEAPS     0xABC28B8u              /* the three script heap contexts */
#define SCR_DELEGATE  0xA2AD150u              /* type descriptor of a script delegate */
static uint32_t g_rw_cb;                      /* registration id of the radio wheel's callback while it is open; 0 = closed */
static uint32_t cb_function(uint32_t h) {     /* the script function a callback's handle runs; 0 = none / not read */
    uint64_t ctx[3] = {0}, slot = 0, d[4] = {0}; uint32_t heap = 0, idx = (h >> 4) & 0xFFFF;
    struct { uint64_t base; uint32_t cap, stride; } t = {0};
    if (!(h & 0x80000000u) || rc_rd(g_base + SCR_HEAPS, ctx, sizeof ctx)) return 0;
    for (int i = 0; i < 3; i++) {
        if (!ctx[i] || rc_rd(ctx[i] + 0x17E8, &heap, 4) || heap != ((h >> 28) & 7)) continue;
        if (rc_rd(ctx[i] + 0x15A8 + (h & 0xF) * 0x40ull, &t, sizeof t) || !t.base || t.stride != 8 || idx >= t.cap ||
            rc_rd(t.base + idx * 8ull, &slot, 8)) return 0;
        slot &= 0x00FFFFFFFFFFFFFFull;
        if (!slot || rc_rd(slot, d, sizeof d) || d[1] != g_base + SCR_DELEGATE || d[2]) return 0;
        return (uint32_t)d[3];
    }
    return 0;
}
static int radio_wheel_open(uint64_t ro) {
    struct { uint32_t cap, count; uint64_t arr; } l = {0};
    struct { uint64_t vt; int32_t kind; uint32_t thread, fn, id; } e;
    uint64_t ent[16];
    if (rc_rd(ro + RO_CALLBACKS, &l, sizeof l) || !l.count || l.count > 16 || l.count > l.cap || !l.arr || rc_rd(l.arr, ent, l.count * 8ull)) return 0;
    for (uint32_t i = 0; i < l.count; i++) {
        if (!ent[i] || rc_rd(ent[i], &e, sizeof e) || e.vt != g_base + RW_CB_VT || e.kind != 1 || !e.id) continue;
        if (e.id == g_rw_cb) return 1;
        uint32_t fn = cb_function(e.fn);
        if (fn == RW_CB_FN) { g_rw_cb = e.id; return 1; }
    }
    return 0;
}
static uint64_t g_ri_st;                      /* the unlocked Custom station (radio inject, set in ri_unlock) */
static int g_rw_entry = -1;                   /* the radio wheel's highlighted entry; -1 = wheel closed / not known yet */
static int g_rw_det;                          /* the one detection line was written this game (console test) */
/* The wheel's own selection events, from the queued-script-event manager (live label, RADIO-INJECT.md sec. 8; upstream
   vipatch.c:1932-1963): listener 0x2C790E9C, manager [RVA 0xE7688E0] (+0x10 lock, +0x30 bucket count low 28 bits, +0x38
   buckets of 0x210 B: 16 control bytes + 16 entries {u64 key, u32 cap, u32 count, u32 head, u32 pad, u64 ring of 24-B
   events}). Queue slot: +0 u32 key (+4 junk), +8 cap, +0xC count, +0x10 head (pop), +0x14 tail (push). Read only; any
   read failing or not sane = no events. */
#define LV_EVENTS 0xE7688E0u
#define LV_LISTEN 0x2C790E9Cull
#define LV_SELECT 0x984750E7u
#define LV_LIST   0x25F3C684u                    /* low half of the event's list value; the high half changes per launch (console 2026-12-03: 0x282C0DFC / lowbit 0x0D2342B2) */
#define RW_TAB    0x77D5B725u                    /* the wheel's own list value for a tab event */
typedef struct { uint64_t key; uint32_t cap, count, head, tail; uint64_t ring; } lv_q;
typedef struct { uint32_t id, index; uint64_t list; uint32_t zero, arg; } lv_ev;
static uint64_t lv_queue(lv_q *q) {             /* the wheel's station-selection queue; 0 = not found / not sane */
    uint64_t mgr = 0, tab = 0; uint32_t n = 0;
    if (rc_rd(g_base + LV_EVENTS, &mgr, 8) || !mgr || rc_rd(mgr + 0x38, &tab, 8) || !tab || rc_rd(mgr + 0x30, &n, 4)) return 0;
    n &= 0xFFFFFFF;
    for (uint32_t b = 0; b < n && b < 64; b++) {
        uint8_t bk[0x210];
        if (rc_rd(tab + b * 0x210ull, bk, sizeof bk)) return 0;
        for (int s = 0; s < 16; s++) {
            memcpy(q, bk + 0x10 + s * 0x20, sizeof *q);
            if (bk[s] < 0x80 && (uint32_t)q->key == (uint32_t)LV_LISTEN)
                return q->cap && q->cap <= 64 && q->ring && q->head < q->cap && q->count <= q->cap ? tab + b * 0x210ull + 0x10 + s * 0x20ull : 0;
        }
    }
    return 0;
}
/* the wheel's station list; Custom's index or -1 */
static int lv_stations(uint64_t *st, uint32_t *wheel) {
    uint64_t ro = 0; *wheel = 0;
    if (rc_rd(g_base + 0xDCEC6C0u, &ro, 8) || !ro || rc_rd(ro + 0x964, wheel, 4) || *wheel < 2 || *wheel > 64 ||
        rc_rd(ro + 0x40, st, *wheel * 8ull)) { *wheel = 0; return -1; }
    for (uint32_t i = 0; i < *wheel; i++) if (st[i] == g_ri_st) return (int)i;
    return -1;
}
/* #139 (lowbit, PR #174): Custom highlighted in the radio wheel, from the wheel's own events in its queue. Opening the
   wheel queues {tab, entry}, a tab change {tab, entry}, L1 / R1 {entry}: LV_SELECT events with list low half 0x77D5B725
   (tab) or LV_LIST (entry; on the RADIO tab its index in the station list +0x40). The ring keeps only the last cap events,
   and other events (X = radio on / off, the weapon wheel) push ours out, so every poll applies the whole ring oldest to
   newest on top of the last result: a tab event clears the entry, an entry event sets it. Cleared while the wheel is
   closed. */
static int wheel_custom_entry(void) {
    lv_q q; lv_ev ev[64]; uint64_t st[64]; uint32_t wheel = 0;
    if (lv_queue(&q) && !rc_rd(q.ring, ev, q.cap * sizeof ev[0]))
        for (uint32_t k = 0; k < q.cap; k++) {
            const lv_ev *e = &ev[(q.head + q.count + k) % q.cap];
            if (e->id != LV_SELECT) continue;
            if ((uint32_t)e->list == RW_TAB) g_rw_entry = -1;
            else if ((uint32_t)e->list == LV_LIST) g_rw_entry = (int)e->index;
        }
    int idx = lv_stations(st, &wheel);
    return idx >= 0 && g_rw_entry == idx;
}
static int inject_active(void);               /* source-agnostic "our station is playing" signal; defined with the inject globals below */
static int wheel_on_custom(void) {
    uint8_t tf[2] = {0}, on = 0; uint64_t ro = 0, cur = 0, em = 0;
    if (!g_ri_st || rc_rd(g_base + RVA_TIMEFLAGS, tf, 2) || !(tf[0] & 0x04) || tf[1] || rc_rd(g_base + 0xDCEC6C0u, &ro, 8) || !ro ||
        !radio_wheel_open(ro)) { g_rw_entry = -1; g_rw_cb = 0; return 0; }
    int hl = wheel_custom_entry();            /* every poll while open: it follows the wheel's events */
    if (rc_rd(ro + 0xF68, &cur, 8) || rc_rd(ro + 0xF90, &em, 8) || rc_rd(ro + 0x1008, &on, 1)) return 0;
    int r = hl && (inject_active() || (cur == g_ri_st && on == 1 && em));
    if (!g_rw_det) { g_rw_det = 1; lg("Radio: wheel on Custom detect: callback=%u slot=%d -> %d", g_rw_cb, g_rw_entry, r); }
    return r;
}

/* P5 live covers: folder globals needed by m3_repaint (moved up from line 1033/1128) */
#define FIC_MAX 16
static int g_fic_n, g_fic_songs[FIC_MAX], g_fic_cover[FIC_MAX], g_fold, g_fic_i;
static uint64_t g_fic_img[FIC_MAX], g_fic_tex[FIC_MAX], g_fic_ui[FIC_MAX];
static char g_fic_name[FIC_MAX][64];

/* P5 live covers: guarded single-repaint implementation.
 * Targets the texture currently displayed on the wheel (g_show_k).
 * Verifies against the pixels we last wrote there (g_show_art).
 * On success, updates g_show_art = new_k.
 */
static void m3_repaint(int new_k) {
    if (g_m3_aborted) return;
    if (g_m3_count >= 30) return;
    if (g_show_k < 0) return;  /* no displayed texture mapped yet */

    int64_t now = now_ms();
    if (g_m3_last_t && now - g_m3_last_t < 1000) {
        lg("P5M3 skip: spacing %lld ms", (long long)(now - g_m3_last_t));
        return;
    }

    int npics = ip_npics();
    if (new_k < 0 || new_k >= npics) return;
    if (g_show_k >= npics) return;
    uint64_t g_shown = g_fic_tex[g_show_k];
    uint64_t g_new = g_fic_tex[new_k];
    if (!g_shown || !g_new) return;
    if (!tex_dims_ok(g_shown, 1)) return;

    /* Re-read pixel pointer NOW (never cache) */
    uint64_t pix = 0;
    if (phys_rw(g_shown + 0x18, &pix, 8, 0) || !pix || (pix & 3)) {
        lg("P5M3 abort: pixel pointer invalid (grc=%llx pix=%llx)", (unsigned long long)g_shown, (unsigned long long)pix);
        g_m3_aborted = 1;
        return;
    }

    /* Two-span verification: head (16B) and tail (16B at +65520)
     * Verify against what we LAST WROTE (g_show_art), NOT the original art. */
    uint8_t head_got[16], tail_got[16];
    const uint8_t *px_shown = fic_pixels(g_show_art >= 0 ? g_show_art : g_show_k);
    if (phys_rw(pix, head_got, 16, 0) || phys_rw(pix + 65520, tail_got, 16, 0)) {
        lg("P5M3 abort: verify read failed (grc=%llx pix=%llx)", (unsigned long long)g_shown, (unsigned long long)pix);
        g_m3_aborted = 1;
        return;
    }

    /* Compare against RGBA expectation (fic_pixels returns RGBA) */
    int match_rgba = (!memcmp(head_got, px_shown, 16) && !memcmp(tail_got, px_shown + 65520, 16));
    uint8_t head_bgra[16], tail_bgra[16];
    memcpy(head_bgra, px_shown, 16);
    memcpy(tail_bgra, px_shown + 65520, 16);
    for (int i = 0; i < 16; i += 4) {
        uint8_t t = head_bgra[i]; head_bgra[i] = head_bgra[i + 2]; head_bgra[i + 2] = t;
        t = tail_bgra[i]; tail_bgra[i] = tail_bgra[i + 2]; tail_bgra[i + 2] = t;
    }
    int match_bgra = (!memcmp(head_got, head_bgra, 16) && !memcmp(tail_got, tail_bgra, 16));

    if (!match_rgba && !match_bgra) {
        lg("P5M3 abort: verify failed (no write) tex=%d art=%d", g_show_k, g_show_art);
        g_m3_aborted = 1;
        return;
    }

    int this_order = match_bgra ? 1 : -1;
    if (g_m3_order == 0) {
        g_m3_order = this_order;
    } else if (g_m3_order != this_order) {
        lg("P5M3 abort: order mismatch (was %s, now %s)", g_m3_order > 0 ? "bgra" : "rgba", this_order > 0 ? "bgra" : "rgba");
        g_m3_aborted = 1;
        return;
    }

    /* No-op check: target already equals new_k pixels in established order */
    const uint8_t *px_new = fic_pixels(new_k);
    uint8_t head_new[16], tail_new[16];
    if (g_m3_order > 0) {
        memcpy(head_new, px_new, 16);
        memcpy(tail_new, px_new + 65520, 16);
        for (int i = 0; i < 16; i += 4) {
            uint8_t t = head_new[i]; head_new[i] = head_new[i + 2]; head_new[i + 2] = t;
            t = tail_new[i]; tail_new[i] = tail_new[i + 2]; tail_new[i + 2] = t;
        }
    } else {
        memcpy(head_new, px_new, 16);
        memcpy(tail_new, px_new + 65520, 16);
    }
    uint8_t head_cur[16], tail_cur[16];
    if (!phys_rw(pix, head_cur, 16, 0) && !phys_rw(pix + 65520, tail_cur, 16, 0)) {
        if (!memcmp(head_cur, head_new, 16) && !memcmp(tail_cur, tail_new, 16)) {
            lg("P5M3 skip: already painted tex=%d art=%d new=%d", g_show_k, g_show_art, new_k);
            return;
        }
    }

    /* Stage then page-clamped write (<=4 KB per 4 KB page) */
    memcpy(g_m3_buf, px_new, 65536);
    if (g_m3_order > 0) {
        for (size_t i = 0; i < 65536; i += 4) {
            uint8_t t = g_m3_buf[i]; g_m3_buf[i] = g_m3_buf[i + 2]; g_m3_buf[i + 2] = t;
        }
    }
    
    /* Re-read and re-validate pixel pointer immediately before the write */
    uint64_t pix2 = 0;
    if (phys_rw(g_shown + 0x18, &pix2, 8, 0) || !pix2 || (pix2 & 3) || pix2 != pix) {
        lg("P5M3 abort: pixel pointer moved/invalid before write (was %llx now %llx)", (unsigned long long)pix, (unsigned long long)pix2);
        g_m3_aborted = 1;
        return;
    }
    
    int rc = 0;
    for (uint64_t o = 0; o < 65536; ) {
        uint64_t pa = (pix2 + o) & 0xFFFULL;   /* offset within the destination page */
        uint64_t n = 0x1000 - pa;             /* bytes left in this 4 KB page */
        if (n > 65536 - o) n = 65536 - o;
        rc |= kernel_proc_copyin(g_pid, g_m3_buf + o, (intptr_t)(pix2 + o), (int)n);
        o += n;
    }
    if (rc) { lg("P5M3 abort: copyin failed rc=%d", rc); g_m3_aborted = 1; return; }
    g_m3_shown_grc = g_shown;
    g_m3_last_t = now;
    g_m3_count++;
    g_show_art = new_k;  /* the displayed texture now holds new_k's pixels */
    lg("P5M3 repaint tex=%d art=%d -> new=%d grc=%llx pix=%llx order=%s rc=%d",
       g_show_k, g_show_art, new_k, (unsigned long long)g_shown, (unsigned long long)pix2,
       g_m3_order > 0 ? "bgra" : "rgba", rc);
}

/* P5 live covers: guarded restore of a displayed texture back to its OWN art.
 * Writes fic_pixels(k) into g_fic_tex[k]; verifies against what is currently in the
 * texture (g_show_art). On success sets g_show_art = k. Same guards as the repaint
 * path: abort flag, existence, dims, re-read + re-validate the pixel
 * pointer, two 16-byte span verify, order check, no-op skip, page-clamped <=4 KB write,
 * and abort on any failure. Called only after the wheel has faded (or to flush before a
 * fast reopen), so the flip-back is never visible. */
static void m3_restore(const int k) {
    if (g_m3_aborted) return;

    int npics = ip_npics();
    if (k < 0 || k >= npics || !g_fic_tex[k]) return;
    uint64_t g_shown = g_fic_tex[k];
    if (!tex_dims_ok(g_shown, 1)) return;

    /* Re-read pixel pointer NOW (never cache) */
    uint64_t pix = 0;
    if (phys_rw(g_shown + 0x18, &pix, 8, 0) || !pix || (pix & 3)) {
        lg("P5M3 abort: restore pixel pointer invalid");
        g_m3_aborted = 1;
        return;
    }

    /* Two-span verification against what is currently in the texture (g_show_art) */
    uint8_t head_got[16], tail_got[16];
    const uint8_t *px_shown = fic_pixels(g_show_art);
    if (phys_rw(pix, head_got, 16, 0) || phys_rw(pix + 65520, tail_got, 16, 0)) {
        lg("P5M3 abort: restore verify read failed");
        g_m3_aborted = 1;
        return;
    }
    int match_rgba = (!memcmp(head_got, px_shown, 16) && !memcmp(tail_got, px_shown + 65520, 16));
    uint8_t head_bgra[16], tail_bgra[16];
    memcpy(head_bgra, px_shown, 16);
    memcpy(tail_bgra, px_shown + 65520, 16);
    for (int i = 0; i < 16; i += 4) {
        uint8_t t = head_bgra[i]; head_bgra[i] = head_bgra[i + 2]; head_bgra[i + 2] = t;
        t = tail_bgra[i]; tail_bgra[i] = tail_bgra[i + 2]; tail_bgra[i + 2] = t;
    }
    int match_bgra = (!memcmp(head_got, head_bgra, 16) && !memcmp(tail_got, tail_bgra, 16));
    if (!match_rgba && !match_bgra) {
        lg("P5M3 abort: restore verify failed tex=%d art=%d", k, g_show_art);
        g_m3_aborted = 1;
        return;
    }

    int this_order = match_bgra ? 1 : -1;
    if (g_m3_order != 0 && g_m3_order != this_order) {
        lg("P5M3 abort: restore order mismatch");
        g_m3_aborted = 1;
        return;
    }

    /* No-op check: target already equals k's own pixels in established order */
    const uint8_t *px_new = fic_pixels(k);
    uint8_t head_new[16], tail_new[16];
    if (this_order > 0) {
        memcpy(head_new, px_new, 16);
        memcpy(tail_new, px_new + 65520, 16);
        for (int i = 0; i < 16; i += 4) {
            uint8_t t = head_new[i]; head_new[i] = head_new[i + 2]; head_new[i + 2] = t;
            t = tail_new[i]; tail_new[i] = tail_new[i + 2]; tail_new[i + 2] = t;
        }
    } else {
        memcpy(head_new, px_new, 16);
        memcpy(tail_new, px_new + 65520, 16);
    }
    uint8_t head_cur[16], tail_cur[16];
    if (!phys_rw(pix, head_cur, 16, 0) && !phys_rw(pix + 65520, tail_cur, 16, 0)) {
        if (!memcmp(head_cur, head_new, 16) && !memcmp(tail_cur, tail_new, 16)) {
            lg("P5M3 skip: restore already painted tex=%d", k);
            return;
        }
    }

    /* Stage then page-clamped write (<=4 KB per 4 KB page) */
    memcpy(g_m3_buf, px_new, 65536);
    if (this_order > 0) {
        for (size_t i = 0; i < 65536; i += 4) {
            uint8_t t = g_m3_buf[i]; g_m3_buf[i] = g_m3_buf[i + 2]; g_m3_buf[i + 2] = t;
        }
    }

    /* Re-read and re-validate pixel pointer immediately before the write */
    uint64_t pix2 = 0;
    if (phys_rw(g_shown + 0x18, &pix2, 8, 0) || !pix2 || (pix2 & 3) || pix2 != pix) {
        lg("P5M3 abort: restore pixel pointer moved/invalid");
        g_m3_aborted = 1;
        return;
    }

    int rc = 0;
    for (uint64_t o = 0; o < 65536; ) {
        uint64_t pa = (pix2 + o) & 0xFFFULL;   /* offset within the destination page */
        uint64_t n = 0x1000 - pa;              /* bytes left in this 4 KB page */
        if (n > 65536 - o) n = 65536 - o;
        rc |= kernel_proc_copyin(g_pid, g_m3_buf + o, (intptr_t)(pix2 + o), (int)n);
        o += n;
    }
    if (rc) { lg("P5M3 abort: restore copyin failed rc=%d", rc); g_m3_aborted = 1; return; }
    g_m3_shown_grc = g_shown;
    g_m3_last_t = now_ms();
    g_m3_count++;
    g_show_art = k;
    lg("P5M3 restore tex=%d art=%d rc=0", k, g_show_art);
}

/* folders in Custom (issues #131 / #149): rc_pad switches folders with L3; FIC_MAX, the state rc_pad uses and the
   fic_save declaration come first here, the definitions sit with the radio-inject state below */
/* FIC_MAX and folder globals moved up before m3_repaint (P5 live covers) */
static void fic_save(void);
__attribute__((unused)) static void ip_folder_changed(void);
static void ip_publish(void);          /* iconpick v3: publish the playlist's entry (defined with the icon block) */
static void m3_repaint(int new_k);  /* P5 live covers: guarded single repaint (targets g_show_k, verifies against g_show_art) */
static void rc_pad(void) {
    if (!g_game || g_rc_state != 2 || !g_rc_play) { g_pad_last = 0; return; }
    uint32_t h = 0;
    if (rc_rd(g_base + PAD0_HELD, &h, 4)) return;
    static int64_t wheel_seen;
    static int wheel_was_open = 0;   /* track previous wheel state for edge detection */
    int64_t now = now_ms();
    int open = wheel_on_custom();             /* the radio wheel itself, not the weapon wheel (#174) */
    if (open) wheel_seen = now;
    int in_wheel = wheel_seen && now - wheel_seen <= 300;

    /* Wheel OPEN rising edge: the game builds and shows the texture for g_pub_k */
    if (open && !wheel_was_open) {
        if (g_m3_restore_k >= 0) {   /* flush a pending deferred restore before the new session */
            m3_restore(g_m3_restore_k);
            g_m3_restore_k = -1;
        }
        g_show_k = g_pub_k;
        g_show_art = g_show_k;
        g_m3_count = 0;      /* per-wheel-open budget */
        g_m3_aborted = 0;    /* a one-off mismatch must not kill the whole session */
        lg("P5M3 wheel open: show_k=%d show_art=%d", g_show_k, g_show_art);
    }
    /* Wheel CLOSE falling edge: defer restoring the displayed texture to its own art until
       the wheel has fully faded (~700 ms), so the flip-back is never visible. */
    if (!open && wheel_was_open) {
        if (g_show_k >= 0 && g_show_art >= 0 && g_show_art != g_show_k) {
            g_m3_restore_k = g_show_k;
            g_m3_restore_t = now;
        }
        g_show_k = -1;
        lg("P5M3 wheel close: show_k=-1");
    }
    wheel_was_open = open;

    /* Deferred restore: once the wheel has fully faded, put the texture back to its own art */
    if (!open && g_m3_restore_k >= 0 && now - g_m3_restore_t > 700) {
        m3_restore(g_m3_restore_k);
        g_m3_restore_k = -1;
    }

    if (open && !g_m3_aborted && g_show_k >= 0 && g_show_art != g_fold) {
        m3_repaint(g_fold);   /* cover is behind the current playlist: catch up (spacing/cap still apply) */
    }

    if (in_wheel) {
        /* Playlist switch with the wheel open on Custom: R3 = next folder, L3 = previous folder, wrapping round
           over the folders with songs (folders in Custom, issues #131 / #149). Pads: L3 0x200, R3 0x400, Left 0x8000.
           Freecam was a VI-Patch-only feature (deleted in P2), so R3 is free here; the L3 + D-pad song skip is off
           while the wheel is open (the wheel is held with D-pad Left, so L3 + Left would also read as "previous
           song"); R2 / L2 below still skip songs there. */
        int nx = (h & 0x400) && !(g_pad_last & 0x400);   /* R3 press edge = next playlist */
        int pv = (h & 0x200) && !(g_pad_last & 0x200);   /* L3 press edge = previous playlist */
        if ((nx || pv) && g_fic_n > 1) {
            int k = g_fold;
            for (int i = 0; i < g_fic_n; i++) {
                k = nx ? (k + 1) % g_fic_n : (k - 1 + g_fic_n) % g_fic_n;
                if (g_fic_songs[k]) break;
            }
            if (k != g_fold) {
                char c[24]; int was = g_fold;
                snprintf(c, sizeof c, "folder %d", k);
                player_cmd(c); g_fold = k; ip_publish();
                /* P5 live covers: guarded single repaint of the DISPLAYED texture (g_show_k) with new folder's pixels */
                if (g_show_k >= 0) { m3_repaint(g_fold); }
                fic_save();
                lg("Radio folders: switch to folder %d: entry published", k);
                lg("Radio: wheel open on Custom: %s: folder %d -> %d (%s)", nx ? "R3" : "L3", was, k, g_fic_name[k]);
            }
        }
    } else {
        /* L3 + D-pad Right / Left = next / previous song (the wheel is not open on Custom) */
        int nx = (h & 0x2200) == 0x2200, pv = (h & 0x8200) == 0x8200;
        int was_nx = (g_pad_last & 0x2200) == 0x2200, was_pv = (g_pad_last & 0x8200) == 0x8200;
        if (nx && !was_nx) { player_cmd("next"); lg("Radio: L3 + Right: next song"); }
        if (pv && !was_pv) { player_cmd("prev"); lg("Radio: L3 + Left: previous song"); }
    }
    /* R2 0x2 / L2 0x1 (console-measured: held words 0x8002 / 0x8001 with the wheel open). Issue #146 (R2 needed 2-3
       presses): the detection ran only on a press -> the first press was dropped; now it runs every poll (rc_pad is
       polled every 50 ms) and a press counts if the wheel was open on Custom within the last 300 ms. A press = one
       trigger held 2 polls OR a quick tap (one trigger for 1 poll, then released). After a skip both triggers must be
       up for 150 ms (analog flicker gave prev + next pairs), plus 400 ms between skips. */
    static uint32_t trig; static int trig_n, trig_done, trig_in; static int64_t trig_lock, trig_up;
    uint32_t t = h & 3; int fire = 0; uint32_t which = 0;
    if (t == 1 || t == 2) {
        if (t == trig) trig_n++; else { trig = t; trig_n = 1; trig_in = open; }   /* #174: the press began in the radio wheel */
        trig_up = 0;
        if (trig_n == 2 && !trig_done) { fire = 1; which = t; }
    } else {
        if (!t && trig && trig_n == 1 && !trig_done) { fire = 1; which = trig; }   /* quick tap, already released */
        if (!t) { if (!trig_up) trig_up = now; if (now - trig_up >= 150) trig_done = 0; } else trig_up = 0;
        trig = 0; trig_n = 0;
    }
    if (fire && now >= trig_lock && trig_in) {
        int r2 = which == 2;
        player_cmd(r2 ? "next" : "prev");
        trig_lock = now + 400; trig_done = 1;
        lg("Radio: wheel open on Custom: %s: %s song", r2 ? "R2" : "L2", r2 ? "next" : "previous");
    }
    g_pad_last = h;
}
/* Radio inject (RADIO-INJECT.md), default when Custom radio is on (tv.txt = old TV path): our songs through the game's own wave
   player. Cave runs/radioinject/ri.c (591 B at RI_CAVE) = slot 0 of the wave player vtable (RVA 0xA395598, original
   GenerateFrame 0x6049F0). State own block 0xE884140 (struct RS in ri.c): +0 game malloc, +0x18 target station sound id,
   +0x20 gain, +0x2C "IRAS". The player (vi-radio-pl.elf, inject mode) fills the ring the cave allocates.
   T1 (console-proven 2026-12-01): any car station. T2: Custom = the real hidden station 0xFD094486 ("Thrillbilly", list
   index 40) unlocked onto the wheel (asset +0x1 flags &= ~0x30, asset +0xC order = last, radio +0x978 = 1 list changed);
   target = its sound id (station +0x8, 52 live). No cloned station in this mode. */
#include "ri_cave.h"
#include "cover_worker_cave.h"
#define RI_CAVE  0xE882800u     /* own memory block (was 0x8F6B9A0) */
#define RI_ST    0xE884140u
#define RI_VT    0xA395598u
#define RI_GENF  0x6049F0u
#define RI_MAGIC 0x53415249u   /* "IRAS": standalone-only; stock VI-Patch uses "IRAD" (0x44415249) so the two players cannot share a ring */
static int g_ri;                              /* 0 not yet, 1 installed, -1 off / failed (this game) */
static int g_ri_conflict_notified;            /* one notification per process, not once per game launch */
static uint64_t g_ri_malloc;
static uint32_t g_ri_target = 0xFFFF;
static uint64_t g_ri_st;                      /* the unlocked hidden station (T2) */
static uint64_t g_ri_iconkey;                 /* Custom's wheel icon key (the donor's), 0 = none */
static int64_t g_hit_t; static uint32_t g_hit_last;   /* inject hits moved recently = our station is playing (any source) */
static int inject_active(void) { return g_hit_t && now_ms() - g_hit_t < 1000; }
#define RI_HASH 0xFD094486u
#define RI_ICON_DONOR 0x914C61B6u                 /* hidden station whose wheel icon Custom borrows (lowbit's choice) */
#define RI_FX_REF 0x0020283Cu                     /* the hidden station's effect reference (asset +0x2C), 01.002.001 */
/* folders in Custom (issues #131 / #149): shared by rc_pad (L3 switches) and the folder code below */
static int g_fic_n = 1, g_fic_i, g_fic_songs[FIC_MAX], g_fic_cover[FIC_MAX], g_fold, g_ip_pinned;  /* g_show_art is declared earlier with g_show_k */
static uint64_t g_fic_img[FIC_MAX], g_fic_tex[FIC_MAX], g_fic_ui[FIC_MAX];   /* image, grcTexture, UI texture per folder */
static char g_fic_name[FIC_MAX][64];       /* folder names from folders.txt (for last-folder.txt) */

static void fic_save(void) {                 /* remember the folder for the next game start (user 2026-12-04) */
    FILE *f = fopen(DIR_ "/last-folder.txt", "w");
    if (f) { fprintf(f, "%s\n", g_fic_name[g_fold]); fclose(f); }
}

static void fic_load(void) {                 /* folders.txt -> count, songs, cover flags; current = first with songs */
    /* Idempotent: only load when we don't have valid folder data yet (g_fic_n <= 1) and folders.txt exists */
    if (g_fic_n > 1) return;
    if (access(DIR_ "/folders.txt", F_OK) != 0) return;
    FILE *f = fopen(DIR_ "/folders.txt", "r"); char l[160]; int n = 0;
    g_fic_n = 1; g_fic_songs[0] = 1; g_fic_cover[0] = 0;
    if (f) {
        if (fgets(l, sizeof l, f)) n = atoi(l);
        if (n < 1) n = 1; if (n > FIC_MAX) n = FIC_MAX;
        for (int k = 0; k < n; k++) { g_fic_songs[k] = 0; g_fic_cover[k] = 0; }
        while (fgets(l, sizeof l, f)) {
            int k = -1, s = 0, c = 0;
            if (sscanf(l, "%d|%d|%d|", &k, &s, &c) == 3 && k >= 0 && k < n) {
                g_fic_songs[k] = s; g_fic_cover[k] = c;
                char *nm = strchr(l, '|'); if (nm) nm = strchr(nm + 1, '|'); if (nm) nm = strchr(nm + 1, '|');
                if (nm) snprintf(g_fic_name[k], sizeof g_fic_name[k], "%s", nm + 1); else g_fic_name[k][0] = 0;
                g_fic_name[k][strcspn(g_fic_name[k], "\r\n")] = 0;
            }
        }
        fclose(f);
        g_fic_n = n;
    }
    g_fold = 0; while (g_fold < g_fic_n - 1 && !g_fic_songs[g_fold]) g_fold++;
    /* last-folder.txt = the folder picked last time (by name, so added / removed folders don't shift it) */
    FILE *lf = NULL;
    if (g_fic_n > 1) lf = fopen(DIR_ "/last-folder.txt", "r");
    if (lf) {
        char nm[64] = ""; if (fgets(nm, sizeof nm, lf)) nm[strcspn(nm, "\r\n")] = 0; fclose(lf);
        for (int k = 0; nm[0] && k < g_fic_n; k++)
            if (g_fic_songs[k] && !strcmp(nm, g_fic_name[k])) {
                if (k != g_fold) { char c[24]; snprintf(c, sizeof c, "folder %d", k); player_cmd(c); g_fold = k; }
                lg("Radio folders: last folder \"%s\" = folder %d", nm, k); break;
            }
    }
    lg("Radio folders: %d folder(s), playing folder %d", g_fic_n, g_fold);
}
static int ri_wanted(void) { return access(RADIO_DIR "/tv.txt", F_OK) != 0; }   /* default; tv.txt = old ShellUI TV path */
/* T2: unlock the hidden station onto the wheel; UI entry icon key cleared (empty box), name via the capture ("Custom") */
static void ri_unlock(uint64_t obj) {
    static uint64_t list[256]; uint32_t count = 0, wheel = 0;
    rc_rd(obj + 0x840, &count, 4); rc_rd(obj + 0x964, &wheel, 4);
    if (!count || count > 256 || rc_rd(obj + 0x40, list, 8ull * count)) { lg("Radio inject: station list unreadable"); return; }
    uint32_t maxo = 0; uint64_t st = 0, as = 0;
    for (uint32_t i = 0; i < count; i++) {
        uint64_t a = 0; uint32_t h = 0, o = 0;
        if (!list[i] || rc_rd(list[i] + 0x368, &a, 8) || !a || rc_rd(a + 8, &h, 4)) continue;
        if (i < wheel && h != RI_HASH && !rc_rd(a + 0xC, &o, 4) && o > maxo && o < 1000000) maxo = o;
        if (h == RI_HASH) { st = list[i]; as = a; lg("Radio inject: hidden station %08x at index %u (%s), station %llx asset %llx", h, i,
                                                     i < wheel ? "on the wheel" : "hidden", (unsigned long long)st, (unsigned long long)as); }
    }
    if (!st) { lg("Radio inject: station %08x not in the list", RI_HASH); return; }
    uint32_t fl = 0, ord = 0; rc_rd(as + 1, &fl, 4); rc_rd(as + 0xC, &ord, 4);
    uint32_t nfl = fl & ~0x30u, nord = maxo + 1000; uint8_t one = 1;
    int r = 0;
    if (nfl != fl) r |= rc_wr(as + 1, &nfl, 4);
    if (ord <= maxo) r |= rc_wr(as + 0xC, &nord, 4); else nord = ord;
    r |= rc_wr(obj + 0x978, &one, 1);
    lg("Radio inject: unlock flags %08x -> %08x, order %u -> %u (wheel max %u), list changed rc %d", fl, nfl, ord, nord, maxo, r);
    /* Stereo (issue #160, by lowbit, PR #172): the station's settings name an effect (asset +0x2C; 139 of the 141 stations
       have none) that the game puts on the station's stereo submix each time the radio starts it, and that effect plays its
       left input on both sides: our right channel was lost after the wave player. No effect = stereo, like any game
       station. Only the known reference is cleared; anything else is left as it is. */
    uint32_t fx = 0, nofx = 0xFFFFFFFFu;
    if (rc_rd(as + 0x2C, &fx, 4)) lg("Radio inject: station effect unreadable: left alone (Custom stays mono)");
    else if (fx == RI_FX_REF) lg("Radio inject: station effect %08x -> none (stereo) rc %d", fx, rc_wr(as + 0x2C, &nofx, 4));
    else if (fx != nofx) lg("Radio inject: station effect %08x is not the known one: left alone", fx);
    g_ri_st = st;
    /* UI entry of the station ([obj+8], 0x18 B {hash, text key, u64 icon keys, ..}): icon keys +8 = the donor station's
       (RI_ICON_DONOR, a station that is not on the wheel), else 0 = empty box. Idea from lowbit's viradio (PR #122). */
    uint64_t tab = 0; uint16_t cnt = 0; int ci = -1; uint64_t dk = 0;
    rc_rd(obj + 0x8, &tab, 8); rc_rd(obj + 0x10, &cnt, 2);
    for (int i = 0; tab && i < cnt && i < 64; i++) {
        uint32_t h = 0;
        if (rc_rd(tab + (uint64_t)i * 0x18, &h, 4)) continue;
        if (h == RI_HASH) ci = i;
        else if (h == RI_ICON_DONOR) rc_rd(tab + (uint64_t)i * 0x18 + 8, &dk, 8);
    }
    for (uint32_t i = 0; dk && i < wheel && i < count; i++) {   /* the donor must not be on the wheel itself */
        uint64_t a = 0; uint32_t h = 0;
        if (list[i] && !rc_rd(list[i] + 0x368, &a, 8) && a && !rc_rd(a + 8, &h, 4) && h == RI_ICON_DONOR) { dk = 0; lg("Radio inject: icon donor %08x is on the wheel: no icon", RI_ICON_DONOR); }
    }
    if (ci >= 0) {
        uint64_t ik = 0; rc_rd(tab + (uint64_t)ci * 0x18 + 8, &ik, 8);
        g_ri_iconkey = dk;
        lg("Radio inject: UI entry %d icon key %llx -> %llx (donor %08x) rc %d", ci, (unsigned long long)ik, (unsigned long long)dk,
           RI_ICON_DONOR, ik != dk ? rc_wr(tab + (uint64_t)ci * 0x18 + 8, &dk, 8) : 0);
    }
    /* name text of 0xFD094486 -> "Custom" now via text_store (ri_label), no capture cave */
}
static int ri_state_write(void) {             /* fields the payload owns; ring / positions stay */
    uint32_t ver = 0; phys_rw(g_base + RI_ST + 0x2C, &ver, 4, 0);
    if (ver != RI_MAGIC) { static const uint8_t z[0x80]; if (phys_rw(g_base + RI_ST, (void *)z, sizeof z, 1)) return -1; }
    float gn = 1.0f / 32768.0f; uint32_t m = RI_MAGIC;
    return phys_rw(g_base + RI_ST, &g_ri_malloc, 8, 1) | phys_rw(g_base + RI_ST + 0x18, &g_ri_target, 4, 1) |
           (ver != RI_MAGIC ? phys_rw(g_base + RI_ST + 0x20, &gn, 4, 1) : 0) | phys_rw(g_base + RI_ST + 0x2C, &m, 4, 1);
}
static void ri_install(void) {
    if (!ri_wanted()) { g_ri = -1; return; }
    static const char *const libs[] = { "libSceLibcInternal.sprx", "libc.prx", "libSceLibcInternal.prx" };
    uint32_t h = 0; intptr_t m = 0; const char *lib = "";
    for (int i = 0; i < 3 && !m; i++) if (!kernel_dynlib_handle(g_pid, libs[i], &h) && h) { m = kernel_dynlib_dlsym(g_pid, h, "malloc"); lib = libs[i]; }
    if (!m) { lg("Radio inject: malloc not found in the game: off"); g_ri = -1; return; }
    g_ri_malloc = (uint64_t)m;
    /* If we already know the unlocked station (g_ri_st), read its sound ID now so the
       injection cave's RS.target is correct from the first tick, not 0xFFFF. */
    if (g_ri_st) {
        uint16_t id = 0xFFFF;
        if (!rc_rd(g_ri_st + 8, &id, 2) && id != 0xFFFF) {
            g_ri_target = id;
            lg("Radio inject: target = Custom (station %llx) sound id %u (pre-set in ri_install)",
               (unsigned long long)g_ri_st, id);
        }
    }
    uint64_t slot = 0, cave_va = g_base + RI_CAVE;
    if (phys_rw(g_base + RI_VT, &slot, 8, 0) || (slot != g_base + RI_GENF && slot != cave_va)) {
        /* Two radio payloads must never drive the same ring. Whoever owns the wave-player slot first
           wins; we log and back off instead of overwriting a foreign cave. */
        lg("Radio inject: another radio owns the wave player slot (%llx, want %llx): Custom radio off to avoid conflict",
           (unsigned long long)slot, (unsigned long long)(g_base + RI_GENF));
        if (!g_ri_conflict_notified) {
            g_ri_conflict_notified = 1;
            notify("Custom radio: another radio is active; Custom radio off to avoid conflict");
        }
        g_ri = -1; return;
    }
    static uint8_t cave[RI_CAVE_LEN], cur[RI_CAVE_LEN];
    hexb(RI_CAVE_HEX, cave, RI_CAVE_LEN);
    if (phys_rw(g_base + RI_CAVE, cur, RI_CAVE_LEN, 0)) { lg("Radio inject: cave area unreadable: off"); g_ri = -1; return; }
    if (memcmp(cur, cave, RI_CAVE_LEN)) {
        for (int i = 0; i < RI_CAVE_LEN; i++) if (cur[i]) { lg("Radio inject: cave area 0x%x not free: off", RI_CAVE); g_ri = -1; return; }
        if (phys_rw(g_base + RI_CAVE, cave, RI_CAVE_LEN, 1) || phys_rw(g_base + RI_CAVE, cur, RI_CAVE_LEN, 0) || memcmp(cur, cave, RI_CAVE_LEN)) {
            lg("Radio inject: cave write failed: off"); g_ri = -1; return;
        }
    }
    if (ri_state_write()) { lg("Radio inject: state write failed: off"); g_ri = -1; return; }
    if (slot != cave_va && (phys_rw(g_base + RI_VT, &cave_va, 8, 1) || phys_rw(g_base + RI_VT, &slot, 8, 0) || slot != cave_va)) {
        lg("Radio inject: wave player slot write failed: off"); g_ri = -1; return;
    }
    g_ri = 1;
    lg("Radio inject: on (music through the game's own radio): malloc %llx (%s), cave %llx in wave player slot %llx",
       (unsigned long long)m, lib, (unsigned long long)cave_va, (unsigned long long)(g_base + RI_VT));
}
/* No song line under Custom (as in 1.9; user 2026-12-01: our song name is parked, RADIO-INJECT.md sec. 5). The game's
   "current track of a station" 0x1B482B0 answers NULL (no track) for Custom: 37-byte cave RI_BLANK (v2, blank2.asm) compares rdi with the
   unlocked station pointer (bss RI_BLANK_ST, written here) and otherwise chains to the notrack cave 0xE882170
   (Custom radio group: site 0x1B482B0 -> 0xE882170). All 19 callers handle NULL. */
#define RI_BLANK    0xE882400u     /* own memory block (was 0x8F6AFE0) */
#define RI_BLANK_ST 0xE8841B8u
#define RI_BLANK_HOP 0xE882438u  /* v2 blank cave's 2nd ptr: live label hop station, 0 = none (blank2.asm) */
#define NOTRACK_SITE 0x1B482B0u
static const uint8_t RI_BLANK_CODE[37] = { 0x48, 0x8b, 0x05, 0xb1, 0x1d, 0x00, 0x00, 0x48, 0x39, 0xc7, 0x74, 0x11, 0x48, 0x8b, 0x05,
                                           0x25, 0x00, 0x00, 0x00, 0x48, 0x85, 0xc0, 0x74, 0x08, 0x48, 0x39, 0xc7, 0x75, 0x03, 0x31,
                                           0xc0, 0xc3, 0xe9, 0x4b, 0xfd, 0xff, 0xff };
static const uint8_t RI_BLANK_JMP[7] = { 0xe9, 0x4b, 0xa1, 0xd3, 0x0c, 0x90, 0x90 };  /* site -> RI_BLANK */
static int g_ri_blank;                        /* 0 not yet, 1 in, -1 off */
static void ri_song(void) {
    if (!g_ri_st) return;
    uint64_t cur = 0;
    if (!phys_rw(g_base + RI_BLANK_ST, &cur, 8, 0) && cur != g_ri_st) phys_rw(g_base + RI_BLANK_ST, &g_ri_st, 8, 1);   /* also after the bss clear */
    if (g_ri_blank) return;
    g_ri_blank = -1;
    uint8_t site[7], c[sizeof RI_BLANK_CODE];
    if (phys_rw(g_base + NOTRACK_SITE, site, 7, 0)) return;
    if (!memcmp(site, RI_BLANK_JMP, 7)) { g_ri_blank = 1; return; }
    // Log actual site bytes for debugging
    lg("Radio inject: track site bytes: %02x %02x %02x %02x %02x %02x %02x", site[0], site[1], site[2], site[3], site[4], site[5], site[6]);
    // Accept any valid JMP rel32 (0xE9) or JMP rel8 (0xEB) to notrack cave area (0xE882000..0xE883000)
    if (site[0] == 0xE9) {  // JMP rel32
        int32_t off = *(int32_t*)(site + 1);
        uintptr_t target = NOTRACK_SITE + 5 + off;
        if (target >= 0xE882000 && target <= 0xE883000) {
            lg("Radio inject: track site jumps to notrack cave area (target 0x%lx), patching", target);
        } else {
            lg("Radio inject: track site jumps outside notrack area (target 0x%lx), aborting", target);
            return;
        }
    } else if (site[0] == 0xEB) {  // JMP rel8
        int8_t off = site[1];
        uintptr_t target = NOTRACK_SITE + 2 + off;
        if (target >= 0xE882000 && target <= 0xE883000) {
            lg("Radio inject: track site jumps to notrack cave area (target 0x%lx), patching", target);
        } else {
            lg("Radio inject: track site jumps outside notrack area (target 0x%lx), aborting", target);
            return;
        }
    } else {
        lg("Radio inject: track site is not a jump instruction: song line not blanked");
        return;
    }
    if (phys_rw(g_base + RI_BLANK, c, sizeof c, 0)) return;
    if (memcmp(c, RI_BLANK_CODE, sizeof c)) {
        for (size_t i = 0; i < sizeof c; i++) if (c[i]) { lg("Radio inject: blank cave area not free: song line not blanked"); return; }
        if (phys_rw(g_base + RI_BLANK, (void *)RI_BLANK_CODE, sizeof c, 1) || phys_rw(g_base + RI_BLANK, c, sizeof c, 0) ||
            memcmp(c, RI_BLANK_CODE, sizeof c)) { lg("Radio inject: blank cave write failed"); return; }
    }
    if (phys_rw(g_base + NOTRACK_SITE, (void *)RI_BLANK_JMP, 7, 1)) { lg("Radio inject: track site write failed"); return; }
    g_ri_blank = 1;
    lg("Radio inject: no song line under Custom (site 0x%x -> 0x%x, station %llx)", NOTRACK_SITE, RI_BLANK, (unsigned long long)g_ri_st);
}
/* Custom stays on the vehicle radio (harvested from Leonida Enhanced Edition's ri_stay, adapted).
   The vehicle radio update 0xE422C0 asks the emitter every frame while it plays whether it must leave
   its station: vehicle-emitter vtable slot 0x20 (RVA 0xA350FC0) = 0x1715B40, true when the station is
   locked, hidden, or its +0x64C is 0.0. Cave RI_STAY turns its "leave" into "stay" for Custom's station
   (RI_BLANK_ST) and counts it at RI_STAY_CNT. Every other station gets the original answer. One 8-byte
   vtable write, refused when the slot holds anything else (other game build). */
#define RI_STAY      0xE882500u
#define RI_STAY_CNT  0xE882538u
#define RI_STAY_SLOT 0xA350FC0u
#define RI_STAY_ORIG 0x1715B40u
static const uint8_t RI_STAY_CODE[50] = { 0x55, 0x48, 0x89, 0xE5, 0x53, 0x50, 0x48, 0x89, 0xF3, 0xE8, 0x32, 0x36, 0xE9, 0xF2, 0x84, 0xC0, 0x74, 0x19, 0x48, 0x8B, 0x0D, 0x9F, 0x1C, 0x00, 0x00, 0x48, 0x85, 0xC9, 0x74, 0x0D, 0x48, 0x39, 0xCB, 0x75, 0x08, 0xFF, 0x05, 0x0F, 0x00, 0x00, 0x00, 0x31, 0xC0, 0x48, 0x83, 0xC4, 0x08, 0x5B, 0x5D, 0xC3 };
static int g_ri_stay;                         /* stay cave: 0 not yet, 1 in, -1 off (this game) */
static void ri_stay(void) {
    if (g_ri_stay || !g_ri_st) return;
    g_ri_stay = -1;
    uint64_t slot = 0, cave_va = g_base + RI_STAY;
    uint8_t c[sizeof RI_STAY_CODE];
    if (phys_rw(g_base + RI_STAY_SLOT, &slot, 8, 0) || (slot != g_base + RI_STAY_ORIG && slot != cave_va)) {
        lg("Radio inject: vehicle radio slot reads %llx (want %llx): other game build, Custom can still drop out",
           (unsigned long long)slot, (unsigned long long)(g_base + RI_STAY_ORIG)); return;
    }
    if (phys_rw(g_base + RI_STAY, c, sizeof c, 0)) return;
    if (memcmp(c, RI_STAY_CODE, sizeof c)) {
        for (size_t i = 0; i < sizeof c; i++) if (c[i]) { lg("Radio inject: stay cave area 0x%x not free: Custom can still drop out", RI_STAY); return; }
        if (phys_rw(g_base + RI_STAY, (void *)RI_STAY_CODE, sizeof c, 1) || phys_rw(g_base + RI_STAY, c, sizeof c, 0) ||
            memcmp(c, RI_STAY_CODE, sizeof c)) { lg("Radio inject: stay cave write failed"); return; }
    }
    if (slot != cave_va && (phys_rw(g_base + RI_STAY_SLOT, &cave_va, 8, 1) || phys_rw(g_base + RI_STAY_SLOT, &slot, 8, 0) ||
                            slot != cave_va)) { lg("Radio inject: vehicle radio slot write failed"); return; }
    g_ri_stay = 1;
    lg("Radio inject: vehicles keep Custom (slot 0x%x -> 0x%x)", RI_STAY_SLOT, RI_STAY);
}
/* Song in the wheel label (idea and method from lowbit's viradio, PR #122, adapted to the game-audio Custom radio):
   Custom's name on the wheel is the game text object of key 0xFD094486 ({vtable VA 0xA7B7D20, char*}, captured by
   rc_cap_install / rc_cap_poll at CAP_RES). Its string pointer goes to one of two buffers of ours in free bss, used in
   turn so the game never reads a half-written text: "Custom~n~<song>" while the radio is on (~n~ = the game's line
   break), "Custom" when off. The song name is the staging text vi-radio-pl.elf writes (0xE884000). The wheel builds the
   label when its selection changes, so a new song shows the next time the wheel moves onto Custom.
   First wheel view: the object has been at VA 0x80616726D10 on every launch (lowbit); while the capture waits, it is
   checked (class + the rest of "Thrillbilly Mud Club Radio") and filled into the capture slot, so rc_cap_poll finishes
   before anyone opens the wheel. Not that object: the capture waits for the wheel as before. */
#define RI_STG     0xE884000u                    /* song name, written by vi-radio-pl.elf */
#define RI_LBL_A   0xE884400u
#define RI_LBL_B   0xE884500u
#define RI_LBL_N   0x100u
#define RI_LBL_OBJ 0x80616726D10ull
static uint64_t g_lbl_obj, g_lbl_orig; static char g_lbl_last[RI_LBL_N]; static int g_lbl_on;
/* PR #215: label re-arm machinery */
static uint64_t g_lbl_good, g_lbl_lost;
static uint32_t g_lbl_calls;
static int g_lbl_rearms, g_lbl_bad, g_lbl_blips;
static int64_t g_lbl_rearm_t, g_lbl_live_t, g_lbl_ran_t, g_lbl_seen_t;
static int g_lv_req; static int64_t g_lv_req_t; static char g_lv_prev[RI_LBL_N];   /* live label: the text changed (lv_tick) */

/* PR #215: ri_label_lost - called when the label object is lost or rebuilt */
static void ri_label_lost(uint64_t obj, const char *why) {
    uint32_t calls = 0;
    phys_rw(g_base + RI_ST + 0x30, &calls, 4, 0);   /* RS call count at +0x30 */
    int64_t now = now_ms();
    if (g_lbl_live_t && now - g_lbl_live_t > 1000) {   /* payload suspended >1 s */
        g_lbl_bad = 0; g_lbl_live_t = 0;
    }
    g_lbl_bad++;
    /* require the game to have run (call count moving) within 1 s */
    if (calls == g_lbl_calls && g_lbl_seen_t && now - g_lbl_seen_t > 1000) {
        g_lbl_bad = 0; return;
    }
    g_lbl_calls = calls;
    g_lbl_seen_t = now;
    /* require 10 s of continuous wrongness */
    if (g_lbl_bad < 10) return;
    if (obj == g_lbl_lost) return;   /* log once per object */
    g_lbl_lost = obj;
    lg("Radio inject: wheel label object %llx %s", (unsigned long long)obj, why);
    /* re-arm disabled: name capture removed, station name now via text_store */
}

/* PR #215: ri_label_fine - called when the label is fine */
static void ri_label_fine(uint64_t obj) {
    if (g_lbl_blips < 10) {
        lg("Radio inject: wheel label fine on object %llx", (unsigned long long)obj);
        g_lbl_blips++;
    }
    g_lbl_bad = 0;
    g_lbl_live_t = 0;
    g_lbl_good = obj;
    g_lbl_lost = 0;
}

/* Find the station name text object: the known-good fixed VA (RI_LBL_OBJ, as v0.2.0-beta used),
   guarded by the same vtable check ri_label() applies. The broken text_store walk is skipped.
   Returns the object pointer, or 0 if the guard fails. */
static uint64_t ri_find_name_object(void) {
    if (!g_base) return 0;
    uint64_t obj = RI_LBL_OBJ, vt = 0;
    if (rc_rd(obj, &vt, 8)) return 0;
    if (vt != g_base + 0xA7B7D20u - 0x400000u) return 0;
    return obj;
}

static void ri_label(void) {
    /* Find the station name text object via text_store (replaces capture cave). */
    uint64_t obj = ri_find_name_object();
    if (!obj) return;   /* fail-safe: object not found or vtable guard failed, name stays original */

    uint64_t vt = 0, str = 0, a = g_base + RI_LBL_A, b = g_base + RI_LBL_B;
    if (rc_rd(obj, &vt, 8)) { ri_label_lost(obj, "is gone (unreadable): the game rebuilt its text"); return; }
    if (vt != g_base + 0xA7B7D20u - 0x400000u || rc_rd(obj + 8, &str, 8) || !str) { ri_label_lost(obj, "is no text object any more: the game rebuilt its text"); return; }
    int mine = str == a || str == b;
    if (obj != g_lbl_obj) { g_lbl_obj = obj; g_lbl_orig = 0; g_lbl_last[0] = 0; }
    if (!mine) {   /* take the object only while it still holds the hidden station's own name: if the game reused it for
                      another text (mixed wheel names, user 2026-12-03), writing would put "Custom" on that other name */
        char cur[128] = {0}; static uint64_t warned;
        int rr = rc_rd(str, cur, sizeof cur - 1);   /* its own name, or "Custom" from a previous run */
        if (rr || !label_text_is_custom(cur, sizeof cur)) {
            if (warned != str) {
                warned = str;
                for (size_t i = 0; i < sizeof cur - 1; i++) if ((unsigned char)cur[i] < 0x20) cur[i] = '.';
                lg("Radio inject: wheel label object %llx now holds \"%s\" (string %llx): not Custom's, not written", (unsigned long long)obj, cur, (unsigned long long)str);
            }
            if (obj == g_lbl_good) ri_label_lost(obj, "was reused for another text");
            return;
        }
        g_lbl_orig = str; g_lbl_last[0] = 0;
        lg("Radio inject: wheel label object %llx (string %llx)", (unsigned long long)obj, (unsigned long long)str);
    }
    ri_label_fine(obj);                          /* the label works with this object (PR #215) */
    /* radio on (any station, like the game's stations) held 0.5 s, and a song name from the player */
    uint64_t ro = 0; uint8_t on = 0; char song[128] = {0}, t[RI_LBL_N], now[RI_LBL_N];
    rc_rd(g_base + 0xDCEC6C0u, &ro, 8); if (ro) rc_rd(ro + 0x1008, &on, 1);
    int active = on == 1 || inject_active();       /* source-agnostic: car, stereo, headphones */
    static int seen; static int64_t seen_t;
    if (active != seen) { seen = active; seen_t = now_ms(); }
    if (now_ms() - seen_t >= 500) g_lbl_on = seen;
    phys_rw(g_base + RI_STG, song, sizeof song - 1, 0);
    if (g_lbl_on && song[0]) {                     /* L2 / R2 skip hint + L3 / R3 playlist hint, the game's own glyphs */
        /* Skip-song hint (L2/R2) always; the playlist-switch hint (L3 = previous, R3 = next) only when more than one
           playlist exists. INPUT_SCRIPT_LS / RS are the game's input-name glyphs for L3 / R3, next to INPUT_SCRIPT_LT
           / RT (Leonida EE precedent, 2026-12-24). */
        char hint[128];
        if (g_fic_n > 1)
            snprintf(hint, sizeof hint, "~n~~n~~INPUT_SCRIPT_LT~ / ~INPUT_SCRIPT_RT~ Skip Song | ~INPUT_SCRIPT_LS~ / ~INPUT_SCRIPT_RS~ Prev / Next Playlist");
        else
            snprintf(hint, sizeof hint, "~n~~n~~INPUT_SCRIPT_LT~ / ~INPUT_SCRIPT_RT~ Skip Song");
        /* the player writes the lines itself (<= 80 bytes): station or folder ~n~ title [~n~ artist]; an older player
           wrote one line "Artist - Title" without a ~n~, then "Custom" goes on top as before */
        int lines = strstr(song, "~n~") != NULL;
        size_t room = RI_LBL_N - 1 - (lines ? 0 : 9) - strlen(hint), n = strnlen(song, sizeof song - 1);
        if (n > room) { n = room; while (n && ((unsigned char)song[n] & 0xC0) == 0x80) n--; while (n && song[n - 1] == '~') n--; }
        song[n] = 0;
        snprintf(t, sizeof t, lines ? "%s%s" : "Custom~n~%s%s", song, hint);
    } else snprintf(t, sizeof t, "Custom");
    size_t l = strlen(g_lbl_last) + 1;
    if (mine && g_lbl_last[0] && (rc_rd(str, now, l) || memcmp(now, g_lbl_last, l))) g_lbl_last[0] = 0;
    if (!strcmp(t, g_lbl_last)) return;
    uint64_t buf = str == a ? b : a;
    if (phys_rw(buf, t, strlen(t) + 1, 1) || rc_wr(obj + 8, &buf, 8)) { lg("Radio inject: wheel label write failed"); return; }
    strcpy(g_lbl_last, t);
    if (mine) phys_rw(str, t, strlen(t) + 1, 1);      /* the old buffer too: a view still holding the old pointer shows the
                                                           new song, not the previous one (flicker, console 2026-12-03) */
    lg("Radio inject: wheel label \"%s\"", t);
    /* live label v3: only a new SONG starts a hop (both texts carry a song); "Custom" <-> "Custom~n~song" (the radio
       switching off/on while the player scrolls the wheel) never does (console 2026-12-03: hops during scrolling) */
    if (g_lv_prev[0] && strcmp(t, g_lv_prev) && strstr(t, "~n~") && strstr(g_lv_prev, "~n~")) { g_lv_req = 1; g_lv_req_t = now_ms(); }   /* both carry a song */
    snprintf(g_lv_prev, sizeof g_lv_prev, "%s", t);
}
/* Station bitmap (own block RI_BM, ri.c v2): every station sound id marked here gets our music in the inject cave, besides
   RS.target. Used by the live label hop (the neighbour plays our song during the hop = no blip of its own music) and by
   the folder stations. A local copy; written whole when it changes and checked again every second (the own block is
   new at every game start). */
#define RI_BM 0xE882C00u
static uint8_t g_rbm[128]; static int g_rbm_dirty = 1; static int64_t g_rbm_chk;
static void rbm_set(uint32_t id, int on) {
    if (id >= 1024) return;
    uint8_t b = g_rbm[id >> 3], m = (uint8_t)(1u << (id & 7)), nb = on ? (uint8_t)(b | m) : (uint8_t)(b & ~m);
    if (nb != b) { g_rbm[id >> 3] = nb; g_rbm_dirty = 1; }
}
static void rbm_sync(void) {
    int64_t now = now_ms();
    if (!g_rbm_dirty && now - g_rbm_chk < 1000) return;
    g_rbm_chk = now;
    uint8_t cur[128];
    if (!g_rbm_dirty && !phys_rw(g_base + RI_BM, cur, sizeof cur, 0) && !memcmp(cur, g_rbm, sizeof cur)) return;
    if (!phys_rw(g_base + RI_BM, g_rbm, sizeof g_rbm, 1)) g_rbm_dirty = 0;
}
static uint32_t g_lv_mute = 0xFFFF; static int64_t g_lv_mute_end; static int g_lv_blankhop;   /* the hop station's sound id while it plays our song */
static void lv_mute(uint64_t st) {
    uint16_t id = 0xFFFF;
    if (g_lv_mute != 0xFFFF) { rbm_set(g_lv_mute, 0); g_lv_mute = 0xFFFF; }
    if (st && !rc_rd(st + 8, &id, 2) && id != 0xFFFF && id != (uint16_t)g_ri_target) { g_lv_mute = id; rbm_set(id, 1); }
    if (g_ri_blank == 1 && st && !phys_rw(g_base + RI_BLANK_HOP, &st, 8, 1)) g_lv_blankhop = 1;   /* no song line for it while the hop runs */
    g_lv_mute_end = 0;
    rbm_sync();
    lg("Radio live label: hop station sound id %u plays our song", g_lv_mute);
}
static void lv_unmute_tick(void) {      /* 1.5 s after the hop ended; at once when the player is on that station by choice */
    if (g_lv_mute == 0xFFFF) {
        if (g_lv_blankhop) { uint64_t z = 0; if (!phys_rw(g_base + RI_BLANK_HOP, &z, 8, 1)) g_lv_blankhop = 0; }
        return;
    }
    int64_t now = now_ms();
    if (!g_lv_mute_end) g_lv_mute_end = now + 1500;
    uint64_t ro = 0, c = 0; uint16_t id = 0xFFFF;
    if (!rc_rd(g_base + 0xDCEC6C0u, &ro, 8) && ro && !rc_rd(ro + 0xF68, &c, 8) && c && !rc_rd(c + 8, &id, 2) && id == g_lv_mute) g_lv_mute_end = now;
    if (now < g_lv_mute_end) return;
    rbm_set(g_lv_mute, 0); g_lv_mute = 0xFFFF; rbm_sync();
    if (g_lv_blankhop) { uint64_t z = 0; if (!phys_rw(g_base + RI_BLANK_HOP, &z, 8, 1)) g_lv_blankhop = 0; }   /* its song line back */
    lg("Radio live label: hop station back to its own music");
}
/* Live label (RADIO-INJECT.md sec. 8; the queue, its slot layout, the wheel's station list and wheel_on_custom are
   above): the wheel builds a station's label only on a selection change, queued as a script event for listener
   0x2C790E9C. A new song text (ri_label, only when both texts carry a song) = a request; lv_tick serves it when the
   wheel has sat on Custom quietly for 0.15 s (queue empty with its head unchanged, buttons quiet), by queueing one
   event for Custom itself (radio.txt live_label=2, default: same-station refresh) or for the neighbour
   (live_label=1), then following it to the end: the wheel rebuilds the label at once. Each write re-reads the queue
   before and after the slot; any difference = the wheel pushed: our event is not used / theirs stands. An event not
   served in 2 s is taken back out, never left to fire later. Verify: radio on the station of the wheel's last own
   event; still wrong = off for this game. At most one hop per label text, 0.7 s apart; 2 failures = off for this
   game; any read failing = nothing written. */
#define LV_PAD_RX 0xE063670u                      /* pad 0 +0x40 RX, +0x44 RY floats (GYRO-SYSTEM.md; right stick verified) */
static int g_lv_cfg = -1, g_lv_off;              /* radio.txt live_label (read once per game); 1 = off for this game */
static struct {
    int stage, fails, heal; int64_t t, open_t, pad_t, q_t, last_hop;
    uint32_t pad_last, q_head, q_cap, head0, idx, other;
    uint64_t entry, ring, neighbour, list; char done_for[RI_LBL_N];   /* list = the wheel's own value, copied */
} g_lv;
static void lv_reset(void) { memset(&g_lv, 0, sizeof g_lv); g_lv_cfg = -1; g_lv_off = 0; g_lv_req = 0; g_lv_prev[0] = 0; }
static int lv_cfg(void) {
    if (g_lv_cfg >= 0) return g_lv_cfg;
    /* default 2 (console 2026-12-04: the same-station refresh is smooth, ~65 ms, names stay right with the tail fix);
       radio.txt live_label=0 off, 1 = the old neighbour hop */
    FILE *f = fopen(RADIO_DIR "/radio.txt", "r"); char l[128];
    g_lv_cfg = 2;
    /* 1 = hop via the neighbour station; 2 = one "focus Custom" event for Custom itself (no hop, no flicker; test
       2026-12-04: the game's own list code re-sends focus for the current index to refresh, LVBUG.md) */
    if (f) { while (fgets(l, sizeof l, f)) if (!strncmp(l, "live_label=", 11)) { int v = atoi(l + 11); g_lv_cfg = v == 1 || v == 2 ? v : 0; } fclose(f); }
    lg("Radio live label: %s (radio.txt live_label=%d)", g_lv_cfg == 2 ? "on, same-station refresh" : g_lv_cfg ? "on, hop" : "off", g_lv_cfg);
    return g_lv_cfg;
}
/* newest station selection in the ring (an X press queues 0xB841988C after it: lowbit, PR #175); 0 = found */
static int lv_last_sel(const lv_q *q, lv_ev *out) {
    for (uint32_t k = 1; k <= q->cap; k++) {
        lv_ev e; if (rc_rd(q->ring + (uint64_t)((q->tail + q->cap - k) % q->cap) * sizeof e, &e, sizeof e)) return -1;
        if (e.id == LV_SELECT && (uint32_t)e.list == LV_LIST) { *out = e; return 0; }
    }
    return -1;
}
static uint64_t lv_cur(void) { uint64_t ro = 0, c = 0; if (rc_rd(g_base + 0xDCEC6C0u, &ro, 8) || !ro || rc_rd(ro + 0xF68, &c, 8)) return 0; return c; }
/* one event into the EMPTY queue at head: 0 = ours is in (pending or taken), -1 = nothing done, -2 = the wheel pushed too */
static int lv_put(uint32_t index, uint32_t head, uint32_t cap) {
    lv_q q; uint64_t e = lv_queue(&q);
    if (!e || e != g_lv.entry || q.count || q.head != head || q.tail != head || q.cap != cap || q.ring != g_lv.ring) return -1;
    lv_ev ev = { LV_SELECT, index, g_lv.list, 0, 7 }, chk; uint32_t one = 1, nt = (head + 1) % cap;
    uint64_t slot = q.ring + (uint64_t)head * sizeof ev;              /* = ring[tail] (healthy, empty queue) */
    if (rc_wr(slot, &ev, sizeof ev)) return -1;                   /* slot first: the dispatcher reads it only once count = 1 */
    if (lv_queue(&q) != e || q.count || q.head != head || q.tail != head) return -1;   /* the wheel pushed meanwhile */
    if (rc_wr(e + 0x14, &nt, 4) == -1) return -1;                 /* tail + 1, like the game's push */
    if (rc_wr(e + 12, &one, 4) == -1) return -1;                  /* -2 = read back differs (taken already): checked below */
    if (lv_queue(&q) != e || rc_rd(slot, &chk, sizeof chk) || memcmp(&chk, &ev, sizeof ev)) return -2;
    if (!((q.count == 1 && q.head == head) || (!q.count && q.head == (head + 1) % cap))) return -2;
    return 0;
}
/* our pending event out again (count 1 -> 0) while it is still the only one, unserved; 0 = taken out */
static int lv_retract(uint32_t head) {
    lv_q q; lv_ev chk; uint32_t zero = 0;
    if (lv_queue(&q) != g_lv.entry || q.count != 1 || q.head != head ||
        rc_rd(q.ring + (uint64_t)head * sizeof chk, &chk, sizeof chk) || chk.id != LV_SELECT || chk.index != g_lv.other) return -1;
    kernel_proc_copyin(g_pid, &zero, (intptr_t)(g_lv.entry + 12), 4);
    kernel_proc_copyin(g_pid, &head, (intptr_t)(g_lv.entry + 0x14), 4);   /* tail back too */
    return lv_queue(&q) == g_lv.entry && !q.count && q.head == head && q.tail == head ? 0 : -1;
}
static int lv_input_idle(int64_t now) {
    uint32_t h = 0; float rs[2] = {0};
    if (rc_rd(g_base + PAD0_HELD, &h, 4) || rc_rd(g_base + LV_PAD_RX, rs, 8)) { g_lv.pad_t = now; return 0; }
    (void)rs;   /* v3b: the stick may stay pushed toward Custom (the wheel's own selection; a move of the highlight is
                   caught by the queue / last-event checks); only buttons count, L2 / R2 must be up */
    if (h != g_lv.pad_last || (h & 3)) { g_lv.pad_last = h; g_lv.pad_t = now; }
    return now - g_lv.pad_t >= 150;                 /* v4: no button change for 0.15 s */
}
static void lv_fail(const char *why) {
    lg("Radio live label: %s", why);
    g_lv.stage = 0;
    if (++g_lv.fails >= 2 && !g_lv_off) { g_lv_off = 1; lg("Radio live label: off for this game (2 failures)"); }
}
static void lv_to_verify(int64_t now, const char *why) { if (why) lg("Radio live label: %s", why); g_lv.stage = 3; g_lv.t = now; }
/* every 50 ms (game loop), Custom by radio inject only */
static void lv_tick(void) {
    if (!g_game || g_rc_state != 2 || g_ri != 1 || !g_ri_st) { g_lv_req = 0; g_lv.stage = 0; return; }
    rbm_sync();
    if (!g_lv.stage) lv_unmute_tick();
    if (g_lv_off || !lv_cfg()) { g_lv_req = 0; g_lv.stage = 0; return; }
    int64_t now = now_ms();
    int open = wheel_on_custom(), idle = lv_input_idle(now);
    if (!open) g_lv.open_t = now;
    lv_q q; uint64_t e = lv_queue(&q);
    {   /* guard (2026-12-04): empty queue with head != tail = broken by an old push (ours before this fix, or an earlier
           payload in this game): head = tail, only when the same values were seen on the previous tick too (50 ms) */
        static uint64_t ge; static uint32_t gh, gt; static int gseen;
        if (e && !q.count && q.cap && q.cap <= 64 && q.head != q.tail && q.tail < q.cap) {
            if (gseen && ge == e && gh == q.head && gt == q.tail) {
                uint32_t t = q.tail; int r = kernel_proc_copyin(g_pid, &t, (intptr_t)(e + 0x10), 4);
                lg("Radio live label: wheel queue repaired (head %u -> tail %u) rc %d", q.head, q.tail, r);
                gseen = 0; e = lv_queue(&q);
            } else { gseen = 1; ge = e; gh = q.head; gt = q.tail; }
        } else gseen = 0;
    }
    if (!e || q.count || q.head != g_lv.q_head || q.cap != g_lv.q_cap) { g_lv.q_t = now; if (e) { g_lv.q_head = q.head; g_lv.q_cap = q.cap; } }
    uint64_t st[64]; uint32_t wheel = 0; lv_ev last;
    if (g_lv.stage == 0) {
        if (!g_lv_req) return;
        if (now - g_lv_req_t > 5000 || (!open && now - g_lv_req_t > 600)) { g_lv_req = 0; return; }   /* not shown now: built fresh on the next view */
        if (!open || now - g_lv.open_t < 150 || !idle || !e || now - g_lv.q_t < 150 || now - g_lv.last_hop < 600) {   /* v4: 0.15 s / 0.15 s / 0.6 s (tail fixed) */
            static int64_t why_for;                   /* once per request, after 1.5 s: which rule holds the hop back */
            if (now - g_lv_req_t > 1500 && why_for != g_lv_req_t) {
                why_for = g_lv_req_t;
                lg("Radio live label: waiting: wheel on Custom %d (%lld ms), buttons quiet %d, queue %d (quiet %lld ms: count %u head %u cap %u), since last hop %lld ms",
                   open, (long long)(now - g_lv.open_t), idle, e != 0, (long long)(now - g_lv.q_t), q.count, q.head, q.cap, (long long)(now - g_lv.last_hop));
            }
            return;
        }
        if (!strcmp(g_lbl_last, g_lv.done_for)) { g_lv_req = 0; return; }
        int idx = lv_stations(st, &wheel);
        if (idx < 0 || lv_last_sel(&q, &last)) { g_lv_req = 0; return; }
        if (last.id != LV_SELECT || (uint32_t)last.list != LV_LIST || last.index != (uint32_t)idx) {
            lg("Radio live label: wheel's last event %08x idx %u list %016llx is not Custom (%d): no hop",
               last.id, last.index, (unsigned long long)last.list, idx);
            g_lv_req = 0; return;
        }
        uint32_t other = lv_cfg() == 2 ? (uint32_t)idx : (uint32_t)idx + 1 < wheel ? (uint32_t)idx + 1 : (uint32_t)idx - 1;
        g_lv_req = 0;
        if (!st[other]) return;
        g_lv.list = last.list; g_lv.entry = e; g_lv.ring = q.ring; g_lv.head0 = q.head; g_lv.idx = (uint32_t)idx; g_lv.other = other; g_lv.neighbour = st[other];
        g_lv.heal = 0; g_lv.last_hop = now; snprintf(g_lv.done_for, sizeof g_lv.done_for, "%s", g_lbl_last);
        if (other != (uint32_t)idx) lv_mute(st[other]);   /* before the event: the neighbour never plays its own song */
        int r = lv_put(other, q.head, q.cap);      /* v3: one event at a time again, like the PR (the one-write v2 is
                                                      suspected in the mixed names/icons, console 2026-12-03) */
        if (r == -1) { lg("Radio live label: queue changed before the write: no hop"); g_lv_mute_end = now; return; }
        if (r == -2) { lv_to_verify(now, "the wheel pushed during the write: checking it"); return; }
        g_lv.stage = other == (uint32_t)idx ? 4 : 1; g_lv.t = now;
        if (g_lv.stage == 4) lg("Radio live label: focus event for Custom %u (no hop)", (unsigned)idx);
        else lg("Radio live label: hop to station %u (Custom %u)", other, (unsigned)idx);
        return;
    }
    if (!e || e != g_lv.entry || q.ring != g_lv.ring || q.cap != g_lv.q_cap) { lv_fail("queue moved during the hop: stopped"); return; }
    uint32_t cap = q.cap, h1 = (g_lv.head0 + 1) % cap, h2 = (g_lv.head0 + 2) % cap;
    uint64_t cur = lv_cur();
    if (g_lv.stage == 4) {                        /* mode 2: our one event for Custom pending or taken */
        int pend = q.count == 1 && q.head == g_lv.head0, taken = !q.count && q.head == h1;
        if (taken) { lg("Radio live label: focus event served (%lld ms)", (long long)(now - g_lv.t)); g_lv.stage = 0; g_lv.fails = 0; return; }
        if (!pend) { lv_to_verify(now, "the player moved the wheel: their choice stands"); return; }
        if (now - g_lv.t > 2000) { if (!lv_retract(g_lv.head0)) lv_fail("focus event not served in 2 s: taken back out"); else lv_to_verify(now, "focus event not served in 2 s"); }
        return;
    }
    if (g_lv.stage == 1) {                        /* ours (the neighbour) pending or taken, nothing else may have come */
        int pend = q.count == 1 && q.head == g_lv.head0, taken = !q.count && q.head == h1;
        if (!pend && !taken) { lv_to_verify(now, "the player moved the wheel during the hop: their choice stands"); return; }
        if (pend) {
            if (now - g_lv.t <= 2000) return;
            if (!lv_retract(g_lv.head0)) lv_fail("the neighbour's event was not served in 2 s: taken back out");
            else lv_to_verify(now, "the neighbour's event was not served in 2 s and could not be taken back");
            return;
        }
        if (cur != g_lv.neighbour && now - g_lv.t < 1000) return;      /* wait for the retune (or 1 s) */
        if (!idle && now - g_lv.t < 2000) return;                       /* a quiet moment for the second event */
        if (lv_put(g_lv.idx, h1, cap)) { lv_to_verify(now, "the wheel moved before Custom went back: their choice stands"); return; }
        g_lv.stage = 2; g_lv.t = now;
        return;
    }
    if (g_lv.stage == 2) {                        /* ours (Custom) pending or taken */
        int pend = (q.count == 2 && q.head == g_lv.head0) || (q.count == 1 && q.head == h1), taken = !q.count && q.head == h2;
        if (!pend && !taken) { lv_to_verify(now, NULL); return; }       /* a wheel event after ours: checked */
        if (pend) { if (now - g_lv.t > 2000) lv_to_verify(now, "Custom's event not served in 2 s (it stays, it selects Custom)"); return; }
        if (cur == g_ri_st) { lg("Radio live label: label rebuilt (hop via %u, %lld ms)", g_lv.other, (long long)(now - g_lv.last_hop)); g_lv.stage = 0; g_lv.fails = 0; return; }
        if (now - g_lv.t >= 1000) lv_to_verify(now, NULL);
        return;
    }
    /* stage 3, verify: the wheel's highlight = its last event W (ring[head - 1]); the radio must be on station W */
    if (q.count) { if (now - g_lv.t > 3000) lv_fail("verify: the queue stays busy"); return; }
    if (now - g_lv.t < 300) return;
    lv_stations(st, &wheel);
    if (!wheel || lv_last_sel(&q, &last)) { lv_fail("verify: no radio selection in the queue"); return; }
    if (last.id != LV_SELECT || last.list != g_lv.list || last.index >= wheel) { lv_fail("verify: last event is not a radio selection (no heal)"); return; }
    if (cur == st[last.index]) { lg("Radio live label: verified, radio on the wheel's selection %u", last.index); g_lv.stage = 0; return; }
    if (now - g_lv.t < 1000) return;              /* a retune can take a moment */
    if (g_lv.heal) {
        g_lv_off = 1; g_lv.stage = 0;
        lg("Radio live label: radio %llx is not on the wheel's selection %u after a heal: off for this game", (unsigned long long)cur, last.index);
        return;
    }
    if (!idle) { if (now - g_lv.t > 4000) lv_fail("verify: no quiet moment for the heal"); return; }
    g_lv.heal = 1; g_lv.t = now;
    if (lv_put(last.index, q.head, cap)) { lv_fail("heal: queue changed"); return; }
    lg("Radio live label: heal: event for the wheel's selection %u (radio was %llx)", last.index, (unsigned long long)cur);
}
/* Own wheel icon (RADIO-INJECT.md sec. 7; game facts from the user's notes + our dump decode, our own code). Custom's row
   uses the donor station's icon key (The Vault). That row's texture is swapped for ours; anything failing = The Vault stays.
   The self-driven cover worker (P3-B step 5.2b) replaces the legacy icon hook:
   - No 0x1F6B340 text-lookup hook
   - No 0x8F6AE70 eboot cave blob
   - Cover worker runs in own block 0xE880010/0xE885000, driven by the payload
   - Pixels written directly, texture made via helper thread in own block */
#include "iconpick2.h"                      /* IP2_CAVE_LEN / IP2_CAVE_HEX (runs/iconhold, check_iconpick2.py ALL OK) */
#define RI_HAL_A    0xAF8D9F0u                 /* bss pointers to the two UI HALs; HAL +0x9E80 = texture manager */
#define RI_HAL_B    0xAF8D9F8u
#define RI_TM_VT    0xA3E59A8u                 /* texture manager vtable (RVA) */
#define RI_TEX_VT   0xA3E5C50u                 /* UI texture vtable (RVA; VA 0xA7E5C50) */
static int g_ic;                              /* 0 idle, 1 worker request pending, 2 all folders built, -1 off */
static int64_t g_ic_t;
static uint64_t g_ic_tex, g_ic_orig, g_ic_slot, g_ic_img;
static int g_ic_wait_log;
static const uint8_t IC_NAMES_JMP[8] = { 0xe9, 0xbb, 0x9e, 0x91, 0x0c, 0x90, 0x90, 0x90 };
static uint64_t icon_row_slot(uint64_t key) {
    uint8_t fast = 0; uint64_t arr = 0, tab = 0, page = 0, base = 0; uint16_t n = 0, idx = 0, b2[2];
    uint32_t i0 = (uint32_t)(key & 0xFFF);
    if (phys_rw(g_base + 0xE377BF8u, &fast, 1, 0) || !fast) return 0;
    if (phys_rw(g_base + 0xE379C10u + i0 * 8ull, &arr, 8, 0) || !arr || phys_rw(g_base + 0xE377C00u + i0 * 2ull, &n, 2, 0) || !n || n > 4096) return 0;
    static uint64_t e[4096];
    if (rc_rd(arr, e, n * 8ull)) return 0;
    uint64_t want = key >> 23, mask = (1ull << 41) - 1, hit = 0;
    for (int i = 0; i < n && !hit; i++) if ((e[i] & mask) == want) hit = e[i];
    if (!hit || phys_rw(g_base + 0xE376C00u + ((hit >> 41) & 0xFF) * 8ull, &page, 8, 0) || !page || rc_rd(page, &base, 8) || !base) return 0;
    uint64_t obj = base + ((hit >> 49) << 3);
    if (rc_rd(obj + 6, &idx, 2) || phys_rw(g_base + 0xE76F230u, &tab, 8, 0) || !tab) return 0;
    uint64_t slot = tab + ((uint64_t)idx << 4);
    if (rc_rd(slot + 0xC, &b2[0], 1) || rc_rd(slot + 0xE, &b2[1], 1)) return 0;
    if (!(b2[0] & 0xFF) || !(b2[1] & 0xFF)) return 0;
    return slot;
}
static int tex_dims_ok(uint64_t t, int want128) {
    uint16_t wh[2] = {0};
    if (t < 0x100000000ull || (t & 7) || rc_rd(t + 0x38, wh, 4)) return 0;
    return want128 ? wh[0] == 0x80 && wh[1] == 0x80 : wh[0] >= 1 && wh[0] <= 4096 && wh[1] >= 1 && wh[1] <= 4096;
}
/* validator: image +0x10 == tex, tex vtable 0xA3E5C50, [[tex+0x60]] = grcTexture 128x128 */
static uint64_t ic_check_tex(uint64_t img, uint64_t tex) {
    uint64_t link = 0, vt = 0, p60 = 0, g = 0;
    if (!tex || rc_rd(img + 0x10, &link, 8) || link != tex || rc_rd(tex, &vt, 8) || vt != g_base + RI_TEX_VT ||
        rc_rd(tex + 0x60, &p60, 8) || !p60 || rc_rd(p60, &g, 8) || !tex_dims_ok(g, 1)) {
        lg("Radio icon: texture check failed (image %llx link %llx tex %llx vt %llx grc %llx): The Vault icon stays",
           (unsigned long long)img, (unsigned long long)link, (unsigned long long)tex, (unsigned long long)(vt ? vt - g_base : 0),
           (unsigned long long)g);
        return 0;
    }
    return g;
}

/* --- icon helpers still used by the cover-worker path (P3-B item 6) ------------------------------
   ic_tm()          resolves the UI texture manager pointer via game memory read (HAL A/B +0x9E80)
   ic_pthread_create()  resolves pthread_create from libkernel via dlsym
   ic_usleep()      resolves usleep/nanosleep/sceKernelUsleep from libkernel/libc via dlsym
   These are live (used by cover worker), NOT legacy icon-hook code. */
static uint64_t ic_tm(void) {                 /* the UI texture manager (checked by its vtable) */
    static const uint32_t hals[2] = { RI_HAL_A, RI_HAL_B };
    for (int i = 0; i < 2; i++) {
        uint64_t hal = 0, tm = 0, vt = 0, rt = 0;
        if (phys_rw(g_base + hals[i], &hal, 8, 0) || !hal || rc_rd(hal + 0x9E80, &tm, 8) || !tm || rc_rd(tm, &vt, 8)) continue;
        rc_rd(tm + 0x48, &rt, 8);
        lg("Radio icon: HAL %c %llx texture manager %llx vt %llx render thread %llx", 'A' + i, (unsigned long long)hal,
           (unsigned long long)tm, (unsigned long long)(vt - g_base), (unsigned long long)rt);
        if (vt == g_base + RI_TM_VT) return tm;
    }
    return 0;
}
static uint64_t ic_pthread_create(void) {
    static const char *const libs[] = { "libkernel.sprx", "libkernel_web.sprx", "libkernel_sys.sprx" };
    uint32_t h = 0; intptr_t f = 0;
    for (int i = 0; i < 3 && !f; i++) if (!kernel_dynlib_handle(g_pid, libs[i], &h) && h) f = kernel_dynlib_dlsym(g_pid, h, "pthread_create");
    return (uint64_t)f;
}
static uint64_t ic_usleep(void) {
    static const char *const libs[] = { "libkernel.sprx", "libkernel_web.sprx", "libkernel_sys.sprx", "libSceLibcInternal.sprx", "libc.prx", "libSceLibcInternal.prx" };
    static const char *const syms[] = { "usleep", "nanosleep", "sceKernelUsleep" };
    uint32_t h = 0; intptr_t f = 0;
    for (int li = 0; li < 6 && !f; li++) {
        if (kernel_dynlib_handle(g_pid, libs[li], &h) || !h) continue;
        for (int si = 0; si < 3 && !f; si++) f = kernel_dynlib_dlsym(g_pid, h, syms[si]);
    }
    return (uint64_t)f;
}

#define RI_OWN_ICON 1   /* own VI icon through the image hook (ip_tick, runs/iconfix/ICONFIX.md): the slot swap
                           (ic_follow) crashed when the game unloaded the wheel icons while playing (console 2026-12-03).
                           1 = iconpick v3: ip_tick() hands the wheel our picture and ic_follow() (the old slot swap)
                           stays off; 0 = the pre-v3 path back: ri_icon() makes the picture, ic_follow() swaps it
                           into the slot (The Vault icon stays if that fails too) */
static const uint8_t *fic_pixels(int k) {     /* folder k's cover, else the VI icon */
    static uint8_t px[128 * 128 * 4];
    if (k >= 0 && k < g_fic_n && g_fic_cover[k]) {
        char p[128]; snprintf(p, sizeof p, DIR_ "/covers/%d.rgba", k);
        FILE *f = fopen(p, "rb");
        size_t r = 0; if (f) { r = fread(px, 1, sizeof px, f); fclose(f); }
        int ok = r == sizeof px;
        {   static int dk = -1, dok = -1;          /* DIAG (temporary): once per (folder, result) */
            if (k != dk || ok != dok) { dk = k; dok = ok; lg("Radio folders: cover %d: %s (%u B)", k, ok ? "loaded" : "missing", (unsigned)r); }
        }
        if (ok) return px;
        lg("Radio folders: cover of folder %d unreadable: VI icon", k);
    }
    return RI_ICON_RGBA;
}

/* Cover worker request functions (P3-B step 5.2b) */
static void cw_write_request_block(uint64_t base, int folder);
static void cw_poll_request(uint64_t base);

static void ri_icon(void) {
    static int g_ic_prev = -2;  /* DIAG: track state changes for low-rate logging */
    if (g_ic != g_ic_prev) {
        uint64_t tex_diag = (g_fic_i < FIC_MAX && g_fic_i >= 0) ? g_fic_tex[g_fic_i] : 0;
        lg("Radio icon: loop n=%d i=%d state=%d tex=%llx", g_fic_n, g_fic_i, g_ic, (unsigned long long)tex_diag);
        g_ic_prev = g_ic;
    }
    if (g_ic < 0 || !g_ri_iconkey) return;

    /* Self-driven cover worker path (P3-B step 5.2b): no 0x1F6B340 write, no 0x8F6AE70 blob.
     * State machine:
     *  g_ic == 0: idle, start folder 0 build
     *  g_ic == 1: request written, polling for done
     *  g_ic == 2: all folders built, ready for ip_tick */
    if (g_ic == 0 && !g_fic_i) fic_load();                 /* first call: load folders.txt -> g_fic_n, g_fic_songs, g_fic_cover */

    if (g_ic == 0 && g_fic_i < g_fic_n && g_fic_i < FIC_MAX) {
        /* Start building folder g_fic_i via cover worker */
        cw_write_request_block(g_base, g_fic_i);
        g_ic = 1; g_ic_t = now_ms();
        lg("Radio cover: worker build started for folder %d", g_fic_i);
        return;
    }

    if (g_ic == 1) {
        /* Poll worker for completion */
        cw_poll_request(g_base);

        /* Check if current folder is done (g_fic_tex[g_fic_i] set by cw_poll_request) */
        if (g_fic_i < FIC_MAX && g_fic_tex[g_fic_i]) {
            /* Current folder done, move to next */
            ++g_fic_i;
            if (g_fic_i < g_fic_n && g_fic_i < FIC_MAX) {
                g_ic = 0;  /* will start next folder on next tick */
                lg("Radio cover: folder %d done, moving to folder %d", g_fic_i - 1, g_fic_i);
            } else {
                /* All folders built */
                g_ic = 2; g_ic_wait_log = 0;
                g_ic_img = g_fic_img[0]; g_ic_tex = g_fic_tex[0];
                lg("Radio cover: all %d folder pictures built", g_fic_n);
            }
        } else {
            /* Timeout check */
            if (now_ms() - g_ic_t > 30000) {
                lg("Radio cover: worker timeout for folder %d", g_fic_i);
                g_ic = -1;
            }
        }
        return;
    }

    if (g_ic == 2) {
        /* All done, ip_tick will publish */
        return;
    }
}
/* every 50 ms (game_loop): see 5. above. Pause = byte RVA_TIMEFLAGS + 1 != 0 (lowbit, PR #122). */
static void ic_restore(const char *why) {
    static int n;
    uint64_t cur = 0;
    if (!g_ic_slot || rc_rd(g_ic_slot, &cur, 8)) return;      /* read failed: try again in 50 ms */
    int back = cur == g_ic_tex, r = back ? rc_wr(g_ic_slot, &g_ic_orig, 8) : 0;
    if (n < 20) { n++; lg("Radio icon: %s, slot %llx: %s %llx rc %d", why, (unsigned long long)g_ic_slot,
                          back ? "game's texture back" : "not ours any more, left", (unsigned long long)(back ? g_ic_orig : cur), r); }
    if (!r) { g_ic_slot = 0; g_ic_orig = 0; }
}
static void ic_follow(void) {
    static int n;
    if (RI_OWN_ICON) return;               /* iconpick v3 owns the icon: never swap ours into the game's streaming slot */
    if (!g_game || g_rc_state != 2 || g_ic != 2 || !g_ri_iconkey) return;
    uint8_t tf[2] = {0};
    if (rc_rd(g_base + RVA_TIMEFLAGS, tf, 2)) return;
    if (tf[1]) { ic_restore("game paused"); return; }
    uint64_t slot = icon_row_slot(g_ri_iconkey), cur = 0;
    if (g_ic_slot && slot != g_ic_slot) { ic_restore(slot ? "slot moved" : "slot dropped"); if (g_ic_slot) return; }
    if (!slot || rc_rd(slot, &cur, 8)) {
        if (!g_ic_wait_log++) lg("Radio icon: waiting for the wheel to draw Custom's row once (key %llx)", (unsigned long long)g_ri_iconkey);
        return;
    }
    if (cur == g_ic_tex) return;
    if (!tex_dims_ok(cur, 0)) { if (g_ic_wait_log < 1000) { g_ic_wait_log = 1000; lg("Radio icon: slot %llx holds %llx, not a texture: left alone", (unsigned long long)slot, (unsigned long long)cur); } return; }
    g_ic_orig = cur; g_ic_slot = slot;
    int r = rc_wr(slot, &g_ic_tex, 8);
    if (n < 20) { n++; lg("Radio icon: playing, slot %llx: %llx -> ours %llx rc %d", (unsigned long long)slot, (unsigned long long)cur, (unsigned long long)g_ic_tex, r); }
    if (r) { g_ic_slot = 0; g_ic_orig = 0; }
}
/* Own VI icon v3 (runs/iconfix/ICONFIX.md, console 2026-12-03 crash): the old slot swap (ic_follow, kept here and
   switched off by RI_OWN_ICON) put OUR texture into the game's streaming icon slot; when the game unloads icons (area
   streaming, any time) its free 0x2EDA50 -> 0x8480C50 frees the slot texture through the streaming pool and ours is
   not from it -> int 0x41 at 0x8480CA5. v3 never writes the slot: a hook in 0x2402ED0 (UI image from icon key; site
   0x2402FB0 reads slot +0) hands OUR texture to the image wrap only when the key is Custom's (donor key), every other
   key and every free stays the game's own. Our texture gets one extra ref (+0x46) before the hook ever sees it, so no
   game release can free it. */
/* Own VI icon v3 / iconpick v2 (runs/iconhold/ICONHOLD.md): the hook at 0x2402FB0 hands the wheel OUR picture for
   Custom's icon key, and the cave itself checks before every hand-out that our image still links our UI texture and
   our grcTexture is still pinned (refcount >= 2); otherwise the game's own texture is used. icon.c holds the image
   (+1 at [img+8]); each grcTexture gets +1 at [grc+0x46] before it is published. Nothing of ours is ever put into
   game-owned memory; folders = one fixed entry per folder, switching = one 8-byte store. */
/* iconpick2.h (IP2_CAVE_LEN / IP2_CAVE_HEX) is included with the other radio includes above. */
#define IP_CAVE    0xE882D00u
#define IP_KEY     (IP_CAVE + 0x80)         /* u64 Custom's icon key (donor) */
#define IP_CUR     (IP_CAVE + 0x88)         /* u64 address of the entry handed out, 0 = off (game's own texture) */
#define IP_SEEN    (IP_CAVE + 0x90)         /* u32 seen | used | calls | refused (game writes) */
#define IP_LAST    (IP_CAVE + 0xA0)         /* u64 last key (game writes) */
#define IP_PINNED  (IP_CAVE + 0xA8)         /* u64 folder 0 grc after its pin (payload only) */
#define IP_ENT(k)  (IP_CAVE + 0xC0 + (k) * 0x18)   /* {u64 grc, u64 img, u64 uitex}: written once, then read-only */
#define IP_SIZE    0x240
#define IP_SITE    0x2402FB0u
static const uint8_t IP_SITE_ORIG[8] = { 0x48, 0x8b, 0x31, 0x48, 0x85, 0xf6, 0x74, 0x28 };
static const uint8_t IP_SITE_NEW[8]  = { 0xe9, 0x4b, 0xfd, 0x47, 0x0c, 0x90, 0x90, 0x90 };   /* jmp 0xE882D00; nop x3 */
static int g_ip, g_ip_rebuilds;             /* g_ip: 0 not yet, 1 hooked (cur 0), 2 ours in use, -1 off */
static int g_ip_warned;                     /* once per game: told that cover art is off (code conflict) */

static int ip_install(void) {               /* as the iconfix version, with the v2 cave, 0x240 B checked free */
    uint8_t site[8], cave[IP2_CAVE_LEN], cur[IP_SIZE];
    hexb(IP2_CAVE_HEX, cave, IP2_CAVE_LEN);
    if (!g_own || phys_rw(g_base + IP_SITE, site, 8, 0) || phys_rw(g_base + IP_CAVE, cur, sizeof cur, 0)) return -1;
    if (!memcmp(site, IP_SITE_NEW, 8) && !memcmp(cur, cave, IP2_CAVE_LEN)) return 0;         /* earlier payload */
    if (memcmp(site, IP_SITE_ORIG, 8)) { lg("Radio icon: image site 0x%x is not original: The Vault icon stays", IP_SITE); return -2; }
    for (size_t i = 0; i < sizeof cur; i++) if (cur[i]) { lg("Radio icon: cave 0x%x not free (v1 cave from an older payload? restart the game): The Vault icon stays", IP_CAVE); return -2; }
    uint8_t wh = 0;
    if (rc_rd(g_base + RVA_TIMEFLAGS, &wh, 1) || (wh & 4)) return -1;
    uint64_t key = g_ri_iconkey;
    if (phys_rw(g_base + IP_KEY, &key, 8, 1) || phys_rw(g_base + IP_CAVE, cave, IP2_CAVE_LEN, 1) ||
        phys_rw(g_base + IP_CAVE, cur, IP2_CAVE_LEN, 0) || memcmp(cur, cave, IP2_CAVE_LEN)) { lg("Radio icon: cave write failed"); return -2; }
    if (phys_rw(g_base + IP_SITE, (void *)IP_SITE_NEW, 8, 1) || phys_rw(g_base + IP_SITE, site, 8, 0) || memcmp(site, IP_SITE_NEW, 8)) {
        phys_rw(g_base + IP_SITE, (void *)IP_SITE_ORIG, 8, 1); lg("Radio icon: site write failed"); return -2;
    }
    lg("Radio icon: image hook v2 in (site 0x%x -> 0x%x, key %llx, validator in the cave)", IP_SITE, IP_CAVE, (unsigned long long)g_ri_iconkey);
    return 0;
}
static int ip_alive_k(int k) {
    uint16_t rc = 0; uint64_t g = g_fic_tex[k];
    if (!g || ic_check_tex(g_fic_img[k], g_fic_ui[k]) != g) return 0;   /* ic_check_tex logs a failure */
    return !rc_rd(g + 0x46, &rc, 2) && rc >= 1;
}
static void ip_fill_single(void) {          /* texture from an earlier payload in this game: one folder picture */
    int k = (g_fic_i >= 0 && g_fic_i < FIC_MAX) ? g_fic_i : 0;   /* the folder being made now */
    if (g_fic_tex[k] || !g_ic_tex) return;
    /* Cover worker path: g_ic_img/g_ic_tex/g_fic_ui[k] already set by cw_poll_request */
    g_fic_img[k] = g_ic_img; g_fic_tex[k] = g_ic_tex; g_fic_ui[k] = g_fic_ui[k];
    if (g_fic_i < 1) g_fic_i = 1;
}
static int ip_npics(void) { return g_fic_i < 1 ? 1 : g_fic_i > FIC_MAX ? FIC_MAX : g_fic_i; }   /* pictures made so far; 1 when there is only one (or none yet) */
static void ip_publish(void) {              /* ONE 8-byte store: the cave sees the old entry or the new one, never a mix */
    int k = g_fold < ip_npics() && g_fic_tex[g_fold] ? g_fold : 0;
    if (!g_fic_tex[k]) {                    /* no picture built (the icon hook stepped aside: the site is another mod's):
                                               hand the game nothing (its own icon) rather than a zeroed entry (the cave would fault) */
        uint64_t z = 0; phys_rw(g_base + IP_CUR, &z, 8, 1);
        if (!g_ip_warned) { g_ip_warned = 1; lg("Radio icon: Custom Cover Art off: code conflict (the icon hook site is another mod's): the game's own icon is used"); }
        return;
    }
    uint64_t e = g_base + IP_ENT(k);
    phys_rw(g_base + IP_CUR, &e, 8, 1);
    g_pub_k = k;
    {   static uint64_t de; static int dg = -1;            /* DIAG (temporary): once per (folder, entry) */
        if (e != de || g_fold != dg) { de = e; dg = g_fold;
            lg("Radio icon: publish k=%d cur=%llx entry=%llx", g_fold, (unsigned long long)e, (unsigned long long)g_fic_tex[k]); }
    }
}
/* folder switch: copy the folder's 128x128 RGBA into OUR shown picture's pixel memory. Console 2026-12-04 (peeka /
   pokea): grcTexture +0x18 = pixel memory, linear RGBA, pitch 512, 64 KB, identical to the uploaded rows; a write shows
   at once even with the wheel open. Only our own pinned picture is written (validated first: alive, 128x128). */
/* Not used: writing pixels into the shown texture while the GPU samples it faults (0xa0d0c012, console 12-11 1219am); per-playlist textures are published instead. */
__attribute__((unused)) static void ip_folder_changed(void) {
    if (g_ip != 2 || !g_fic_tex[0] || !ip_alive_k(0)) return;
    uint64_t g = g_fic_tex[0], mem = 0;
    /* console 2026-12-04: the pixel memory is not always 4 KB aligned (1061e2ac00), so instead of guessing from the
       address, check its CONTENT: first and last row must be exactly the pixels we put in (folder g_show_art) */
    if (!tex_dims_ok(g, 1) || rc_rd(g + 0x18, &mem, 8) || mem < 0x100000000ull || (mem & 0xFF)) {
        lg("Radio folders: picture memory not found (%llx): icon stays", (unsigned long long)mem); return;
    }
    int bgra = !access(RADIO_DIR "/icon-bgra.txt", F_OK);
    static uint8_t buf[128 * 512], want[512], got[512];
    /* g_show_art first; then every other folder (console 2026-12-04: after a payload swap mid-game the shown picture still
       holds the folder the EARLIER payload wrote, while this one starts at folder 0) */
    int hit = -1;
    for (int i = -1; i < g_fic_n && hit < 0; i++) {
        int k = i < 0 ? g_show_art : i;
        if (i >= 0 && k == g_show_art) continue;
        const uint8_t *old = fic_pixels(k); int ok = 1;
        for (int rr = 0; rr < 128 && ok; rr += 127) {
            memcpy(want, old + rr * 512, 512);
            if (bgra) for (int x = 0; x < 512; x += 4) { uint8_t t = want[x]; want[x] = want[x + 2]; want[x + 2] = t; }
            if (rc_rd(mem + (uint64_t)rr * 512, got, 512) || memcmp(want, got, 512)) ok = 0;
        }
        if (ok) hit = k;
    }
    if (hit < 0) { lg("Radio folders: memory %llx is not one of our pictures: icon stays", (unsigned long long)mem); return; }
    if (hit != g_show_art) { lg("Radio folders: shown picture is folder %d (an earlier payload's), not %d", hit, g_show_art); g_show_art = hit; }
    const uint8_t *px = fic_pixels(g_fold);
    memcpy(buf, px, sizeof buf);
    if (bgra) for (size_t i = 0; i < sizeof buf; i += 4) { uint8_t t = buf[i]; buf[i] = buf[i + 2]; buf[i + 2] = t; }
    int r = kernel_proc_copyin(g_pid, buf, (intptr_t)mem, sizeof buf);
    if (!r) g_show_art = g_fold;
    lg("Radio folders: folder %d picture written into the shown icon (%llx) rc %d", g_fold, (unsigned long long)mem, r);
}

/* back to "make our pictures again" (after the game's UI dropped them: only seen at the game's core shutdown so far) */
static void ip_rebuild(void) {
    uint64_t zero = 0; phys_rw(g_base + IP_CUR, &zero, 8, 1);   /* cave refuses from now on: The Vault icon */
    if (++g_ip_rebuilds > 2) { g_ip = -1; lg("Radio icon: pictures lost again: The Vault icon for this game"); return; }
    g_ic = 0; g_fic_i = 0; g_ic_tex = 0; g_ic_img = 0; g_ip_pinned = 0;          /* old objects: left as they are (leak) */
    memset(g_fic_tex, 0, sizeof g_fic_tex); memset(g_fic_img, 0, sizeof g_fic_img); memset(g_fic_ui, 0, sizeof g_fic_ui);
    uint64_t z8 = 0; phys_rw(g_base + IP_PINNED, &z8, 8, 1);
    g_ip = 1; lg("Radio icon: our pictures were dropped by the game's UI: making them again (%d)", g_ip_rebuilds);
}
static void ip_tick(void) {                 /* every 250 ms (ri_tick) */
    static int64_t t_log;
    if (g_ip < 0 || !g_ri_iconkey) return;
    if (g_ip == 0) { fic_load(); int r = ip_install(); if (r == -2) g_ip = -1; else if (!r) g_ip = 1; return; }
    if (g_ip == 1) {
        if (g_ic != 2 || !g_ic_tex) return;
        ip_fill_single();
        int n = g_ip_pinned;                /* pin +1 at u16 [grc+0x46] BEFORE any game code can see the grc (unchanged) */
        for (; n < ip_npics(); n++, g_ip_pinned = n) {
            uint64_t g = g_fic_tex[n]; uint16_t rc = 0;
            if (!g) continue;
            if (n == 0) { uint64_t p0 = 0; phys_rw(g_base + IP_PINNED, &p0, 8, 0); if (p0 == g) continue; }
            if (rc_rd(g + 0x46, &rc, 2)) return;
            uint16_t rc1 = (uint16_t)(rc + 1);
            if (rc_wr(g + 0x46, &rc1, 2)) { lg("Radio icon: pin failed: The Vault icon stays"); g_ip = -1; return; }
            if (n == 0) phys_rw(g_base + IP_PINNED, &g, 8, 1);
            lg("Radio icon: folder %d texture %llx refcount %u -> %u (pinned)", n, (unsigned long long)g, rc, rc1);
        }
        for (int k = 0; k < ip_npics(); k++) {                       /* entries: written once, before ip_cur points at them */
            if (!g_fic_tex[k]) continue;
            if (!ip_alive_k(k)) { g_ip = -1; return; }
            uint64_t e[3] = { g_fic_tex[k], g_fic_img[k], g_fic_ui[k] };
            if (phys_rw(g_base + IP_ENT(k), e, sizeof e, 1)) return;
        }
        ip_publish(); g_ip = 2;
        lg("Radio icon: %d picture(s) ready, folder %d's given to the image hook (validator in the cave)", ip_npics(), g_fold);
        {   static int dn = -1, df = -1;                       /* DIAG (temporary): once per (n, folder) */
            if (ip_npics() != dn || g_fold != df) { dn = ip_npics(); df = g_fold;
                uint64_t e0[3] = {0}, e1[3] = {0};
                phys_rw(g_base + IP_ENT(0), e0, sizeof e0, 0);
                if (ip_npics() >= 2) phys_rw(g_base + IP_ENT(1), e1, sizeof e1, 0);
                lg("Radio icon: entries n=%d tex=%llx/%llx img=%llx/%llx ui=%llx/%llx covers=%d/%d", ip_npics(),
                   (unsigned long long)e0[0], (unsigned long long)e1[0], (unsigned long long)e0[1], (unsigned long long)e1[1],
                   (unsigned long long)e0[2], (unsigned long long)e1[2], g_fic_cover[0], g_fic_cover[1]); }
        }
        return;
    }
    uint64_t e = 0;                         /* g_ip == 2: the cave already refuses a dropped picture; we only rebuild */
    if (phys_rw(g_base + IP_CUR, &e, 8, 0) || !e) return;
    int k = (int)((e - g_base - IP_ENT(0)) / 0x18);
    if (k < 0 || k >= FIC_MAX || !ip_alive_k(k)) { ip_rebuild(); return; }
    if (now_ms() - t_log > 30000) {
        uint32_t c[4] = {0}; uint64_t last = 0; uint16_t rc = 0;
        t_log = now_ms(); phys_rw(g_base + IP_SEEN, c, 16, 0); phys_rw(g_base + IP_LAST, &last, 8, 0); rc_rd(g_fic_tex[k] + 0x46, &rc, 2);
        lg("Radio icon: images for Custom %u (ours %u, refused %u), all icon images %u, last key %llx, our refcount %u",
           c[0], c[1], c[3], c[2], (unsigned long long)last, rc);
    }
}

/* Station +0x64C is a per-station float, 1.0 on every station. The car radio's station check
   (emitter vt[0x20], 0x1715B40) treats a station whose +0x64C is 0.0 as one to leave. The game
   writes +0x64C only from an audio controller tied to one named station; the hidden station Custom
   reuses has one, and after it stops the value stays 0.0. Since the stay cave the car no longer
   leaves at 0.0, so this repair only keeps Custom's value at the 1.0 every other station has. */
#define ST_PLAYABLE 0x64Cu
static int64_t g_kp_logged; static uint32_t g_kp_repairs;   /* per game */
static void ri_keep_playable(void) {
    static const float one = 1.0f;
    int64_t logged = g_kp_logged; uint32_t repairs = g_kp_repairs;
    float v = 1.0f; uint64_t as = 0; uint32_t h = 0;
    if (!g_ri_st || rc_rd(g_ri_st + ST_PLAYABLE, &v, 4) || v > 0.0f) return;
    if (rc_rd(g_ri_st + 0x368, &as, 8) || !as || rc_rd(as + 8, &h, 4) || h != RI_HASH) return;
    int r = rc_wr(g_ri_st + ST_PLAYABLE, &one, 4);
    g_kp_repairs = ++repairs;
    if (now_ms() - logged > 60000) {
        g_kp_logged = now_ms();
        lg("Radio inject: Custom station +0x64C was %.3f (game's station controller): set to 1.0 rc %d, %u repairs so far", (double)v, r, repairs);
    }
}
/* Cover worker probe forward declarations (P3-B step 5.2a/5.2b) */
static void cw_write_control_block(pid_t pid, uint64_t base);
static void cw_poll_and_log(uint64_t base);
static void cw_write_request_block(uint64_t base, int folder);
static void cw_poll_request(uint64_t base);

/* every 250 ms while the Custom radio is set up; 1 = inject test active (D3 is not used then) */
static int ri_tick(void) {
    if (!g_ri) ri_install();
    if (g_ri != 1) return 0;
    {   uint32_t h = 0;                     /* source-agnostic: our station is mixed (car/stereo/headphones) when hits moves */
        if (!phys_rw(g_base + RI_ST + 0x34u, &h, 4, 0) && h != g_hit_last) { g_hit_last = h; if (h) g_hit_t = now_ms(); }
    }
    uint32_t ver = 0;
    if (!phys_rw(g_base + RI_ST + 0x2C, &ver, 4, 0) && ver != RI_MAGIC) { lg("Radio inject: state was cleared: written again"); ri_state_write(); }
    ri_song();
    ri_stay();
    ri_label();
    ri_icon();                              /* one picture per folder (own state machine, safe to call every 250 ms tick) */
    if (g_ri == 1) ip_tick();              /* iconpick v3: run while radio inject is active */
    uint16_t id = 0xFFFF;
    if (g_ri_st && !rc_rd(g_ri_st + 8, &id, 2) && id != g_ri_target) {   /* the station's sound id (it can change) */
        g_ri_target = id; phys_rw(g_base + RI_ST + 0x18, &g_ri_target, 4, 1);
        lg("Radio inject: target = Custom (station %llx) sound id %u", (unsigned long long)g_ri_st, id);
    }
    ri_keep_playable();

    /* Cover worker probe polling (P3-B step 5.2a) */
    cw_poll_and_log(g_base);

    {   static int64_t next;
        if (now_ms() >= next) {
            next = now_ms() + 60000;
            uint32_t c[7] = {0}; uint64_t ring = 0; phys_rw(g_base + RI_ST + 0x30, c, 28, 0); phys_rw(g_base + RI_ST + 8, &ring, 8, 0);
            uint32_t pos[2] = {0}; phys_rw(g_base + RI_ST + 0x10, pos, 8, 0);
            uint32_t kept = 0; if (g_ri_stay == 1) phys_rw(g_base + RI_STAY_CNT, &kept, 4, 0);
            lg("Radio inject: ring %llx w %u r %u target %u calls %u hits %u under %u allocs %u blocks %u, vehicles kept Custom %u times", (unsigned long long)ring,
               pos[0], pos[1], g_ri_target, c[0], c[1], c[2], c[3], c[6], kept);
        }
    }
    {   static int64_t diag_next;
        if (now_ms() >= diag_next) {
            diag_next = now_ms() + 1000;
            uint8_t radio_on = 0;
            uint64_t ro = 0;
            rc_rd(g_base + 0xDCEC6C0u, &ro, 8);
            if (ro) rc_rd(ro + 0x1008, &radio_on, 1);
            char song[65] = {0};
            phys_rw(g_base + RI_STG, song, 64, 0);
            /* wheel_on_custom breakdown */
            uint32_t ms = 0; uint8_t tf[2] = {0}; int64_t now = now_ms();
            static uint32_t ms0; static int64_t t0; static float rate = 1;
            rc_rd(g_base + 0xAD9857Cu, &ms, 4);
            rc_rd(g_base + 0xADB71ACu, tf, 2);
            if (!t0 || now - t0 >= 250) { if (t0 && now > t0) rate = (float)(uint32_t)(ms - ms0) / (float)(now - t0); t0 = now; ms0 = ms; }
            uint64_t cur = 0, em = 0;
            if (ro) { rc_rd(ro + 0xF68, &cur, 8); rc_rd(ro + 0xF90, &em, 8); }
            lg("DIAG: lbl_on=%d radio_on=%d song=\"%.60s\" | wheel: rate=%.3f tf0=%02x tf1=%02x ro=%llx cur=%llx on=%d em=%llx ver=%s",
               g_lbl_on, radio_on, song, rate, tf[0], tf[1], (unsigned long long)ro, (unsigned long long)cur, radio_on, (unsigned long long)em, VI_RADIO_VERSION);
        }
    }
    return 1;
}
/* D3, every 250 ms (state 2, read only): inject mode only now. The player is resumed once ri_tick() (the hidden-station
   inject test) passes; where the music is heard is decided by the game (the old vehicle/station clone control is retired). */
static void rc_fast(void) {
    if (!g_game || g_rc_state != 2) return;
    if (ri_tick()) {                          /* inject test: the player always runs, the game decides where it is heard */
        if (!g_rc_play) { player_cmd("resume"); g_rc_play = 1; lg("Radio: player resume"); }
    }
}

static void rows_tick(void) {
    rc_tick();                 /* Custom radio state machine ??? always on in this build */
}
/* once a second while the game runs: make the own memory block once the game has finished starting (timecycle modifier
   table filled and the same count two seconds running), then apply the enabled patches that live in it */
static void own_tick(void) {
    static int last_n = -1;
    if (!g_own_pending) { last_n = -1; return; }
    uint16_t n = 0;
    if (phys_rw(g_base + 0xD797178u, &n, 2, 0)) n = 0;
    if (n <= 0 || n != last_n) { last_n = n; return; }
    if (g_own_next_t && now_ms() < g_own_next_t) return;   /* wait out the backoff between tries */
    int r = own_ensure(g_pid, g_base);
    if (r <= 0) {                                          /* not made: retry with backoff, then skip for this game */
        if (++g_own_try >= OWN_TRIES) {
            g_own_pending = 0; last_n = -1; g_own_try = 0; g_own_next_t = 0;
            lg("Standalone radio: own memory block not made after %d tries: Custom radio disabled this game", OWN_TRIES);
            notify("Custom radio: own memory block unavailable; radio disabled.");
            player_cmd("pause");
            return;
        }
        g_own_next_t = now_ms() + own_backoff_ms[g_own_try - 1];
        lg("Standalone radio: own memory block not made (try %d/%d), retrying in %d ms", g_own_try, OWN_TRIES, own_backoff_ms[g_own_try - 1]);
        return;
    }
    g_own_pending = 0; last_n = -1; g_own_try = 0; g_own_next_t = 0;

    /* Write cover worker control block (P3-B step 5.2a) */
    cw_write_control_block(g_pid, g_base);

    int ng = sizeof GROUPS / sizeof GROUPS[0], ok = 0, bad = 0;
    for (int i = 0; i < ng; i++) {
        const struct pgroup *g = &GROUPS[i];
        if (!g_on[i] || !in_own(g)) continue;
        int st = g_own ? group_state(g_base, g) : S_FAIL;
        if (st == S_DONE) { lg("%s: already in place (own memory block)", g->name); continue; }
        if (st != S_ORIG) log_mixed(g_base, g);
        if (st != S_ORIG || apply_group(g_base, g)) { lg("%s: SKIPPED (own memory block %s, state %d)", g->name, g_own ? "there" : "not made", st); bad++; continue; }
        lg("%s: applied (own memory block)", g->name); ok++;
    }
    if (bad) notify("%d patches could not be added (see /data/vi-radio/radio.log)", bad);
}

/* Cover worker control block (P3-B step 5.2a + 5.2b fix) -- own block 0xE880010
 * struct CW { u8 spawned; u8 alive; u16 _pad; u32 heartbeat; u64 pthread_create; u64 worker_entry; u64 sleep_fn; u64 _reserved; }
 * Control block at CW_BASE (0xE880010), worker entry code at CW_BASE + 0x28 (after 40-byte control block) */
#define CW_BASE 0xE880010u
#define CW_WORKER_ENTRY_OFF 0x28u

/* Cover worker request block (P3-B step 5.2b) -- own block 0xE885000
 * struct CW_REQ { u8 req, done; u16 folder; u32 _pad; u64 factory_addr, gettex_addr, tm, img, tex; u8 pixels[65536]; }
 * Request block at CW_REQ_BASE (0xE885000), pixel buffer follows header (64 B header + 65536 B pixels = 65600 B total) */
#define CW_REQ_BASE 0xE885000u
#define CW_REQ_PIXELS_OFF 0x30u
#define CW_REQ_SIZE (0x30 + 128 * 128 * 4)
#define FACTORY_RVA 0x8EE1900u   /* RawImage::Create */
#define GETTEX_RVA  0x8EF1290u   /* GetTexture */
static void cw_write_control_block(pid_t pid, uint64_t base) {
    uint64_t pc = ic_pthread_create();
    uint64_t sleep_fn = ic_usleep();
    uint64_t entry = base + CW_BASE + CW_WORKER_ENTRY_OFF; /* cw_worker_entry is at cave base + 0x28 */
    uint8_t buf[0x28] = {0};
    buf[0] = 0; /* spawned = 0 */
    buf[1] = 0; /* alive = 0 */
    /* _pad at +2, +3 = 0 */
    /* heartbeat at +4..+7 = 0 */
    memcpy(buf + 8, &pc, 8);      /* pthread_create */
    memcpy(buf + 16, &entry, 8);  /* worker_entry */
    memcpy(buf + 24, &sleep_fn, 8); /* sleep_fn */
    if (phys_rw(base + CW_BASE, buf, sizeof buf, 1)) {
        lg("Cover worker: control block write failed");
    } else {
        lg("Cover worker: control block written (pthread_create=%llx, worker_entry=%llx, sleep_fn=%llx)",
           (unsigned long long)pc, (unsigned long long)entry, (unsigned long long)sleep_fn);
    }

    /* Write cover worker cave CODE at CW_BASE + 0x28 (0xE880038) */
    static uint8_t cw_cave[CW_CAVE_LEN];
    hexb(CW_CAVE_HEX, cw_cave, CW_CAVE_LEN);
    uint64_t cw_code_va = base + CW_BASE + CW_WORKER_ENTRY_OFF;
    uint8_t cur[CW_CAVE_LEN];
    if (phys_rw(cw_code_va, cur, CW_CAVE_LEN, 0)) {
        lg("Cover worker: code area unreadable");
        return;
    }
    if (memcmp(cur, cw_cave, CW_CAVE_LEN)) {
        for (int i = 0; i < CW_CAVE_LEN; i++) if (cur[i]) {
            lg("Cover worker: code area 0x%llx not free", (unsigned long long)cw_code_va);
            return;
        }
        if (phys_rw(cw_code_va, cw_cave, CW_CAVE_LEN, 1) ||
            phys_rw(cw_code_va, cur, CW_CAVE_LEN, 0) ||
            memcmp(cur, cw_cave, CW_CAVE_LEN)) {
            lg("Cover worker: code write failed");
            return;
        }
        lg("Cover worker: code written at 0x%llx (%d bytes)", (unsigned long long)cw_code_va, CW_CAVE_LEN);
    }
}

static void cw_poll_and_log(uint64_t base) {
    static int last_spawned = -1, last_alive = -1, last_heartbeat = -1;
    uint8_t buf[0x28];
    if (phys_rw(base + CW_BASE, buf, sizeof buf, 0)) return;
    int spawned = buf[0];
    int alive = buf[1];
    int heartbeat = *(uint32_t *)(buf + 4);
    if (spawned != last_spawned) {
        lg("Radio cover: worker spawned=%d", spawned);
        last_spawned = spawned;
    }
    if (alive != last_alive) {
        lg("Radio cover: worker alive=%d", alive);
        last_alive = alive;
    }
    if (heartbeat != last_heartbeat && heartbeat > 0) {
        lg("Radio cover: worker alive heartbeat %d", heartbeat);
        last_heartbeat = heartbeat;
    }
}

/* Cover worker request block write (P3-B step 5.2b): write factory addr, gettex addr, tm, and folder pixels.
 * Two-pass protocol: this writes req=1 (pass A: create+fill). Pass B (req=2) is written later by cw_poll_request. */
static void cw_write_request_block(uint64_t base, int folder) {
    uint64_t factory_addr = base + FACTORY_RVA;
    uint64_t gettex_addr = base + GETTEX_RVA;
    uint64_t tm = ic_tm();
    const uint8_t *px = fic_pixels(folder);

    if (!tm) {
        lg("Cover worker: no texture manager, request not written");
        return;
    }
    if (!px) {
        lg("Cover worker: no pixels for folder %d", folder);
        return;
    }

    /* Clear request block header (req = 0 initially; published LAST after pixels) */
    uint8_t hdr[0x30] = {0};
    hdr[0] = 0; /* req = 0 (idle) -- will be set to 1 after pixels are written */
    hdr[1] = 0; /* done = 0 */
    *(uint16_t *)(hdr + 2) = (uint16_t)folder;
    /* _pad at +4..+7 = 0 */
    memcpy(hdr + 8, &factory_addr, 8);
    memcpy(hdr + 16, &gettex_addr, 8);
    memcpy(hdr + 24, &tm, 8);
    /* img/tex at +32/+40 = 0 */

    /* Write pixel buffer FIRST (65536 bytes) */
    if (phys_rw(base + CW_REQ_BASE + CW_REQ_PIXELS_OFF, (void *)px, 128 * 128 * 4, 1)) {
        lg("Cover worker: pixel buffer write failed");
        return;
    }

    /* Ensure pixel buffer is visible before publishing req=1 */
    __atomic_thread_fence(__ATOMIC_RELEASE);

    /* NOW publish the request: write header with req = 1 (pass A: create+fill) */
    hdr[0] = 1; /* req = 1 (pass A) */
    if (phys_rw(base + CW_REQ_BASE, hdr, sizeof hdr, 1)) {
        lg("Cover worker: request header write failed");
        return;
    }

    lg("Cover worker: request written for folder %d (factory=%llx gettex=%llx tm=%llx) -- pass A",
       folder, (unsigned long long)factory_addr, (unsigned long long)gettex_addr, (unsigned long long)tm);
}

/* Write req=2 (pass B: gettexture) to existing request block. Called after pass A completes (done=1). */
static void cw_write_req_pass_b(uint64_t base) {
    uint8_t req = 2; /* req = 2 (pass B: gettexture) */
    if (phys_rw(base + CW_REQ_BASE, &req, 1, 1)) {
        lg("Cover worker: pass B req write failed");
        return;
    }
    lg("Cover worker: pass B (req=2) written");
}

/* Cover worker request poll (P3-B step 5.2b): poll done flag, drive two-pass handshake.
 * State machine (per-folder; req-free, keys off done + local phase):
 *   Phase 0: await pass A complete -> done==1 && img
 *   Phase 1: settle (250ms after phase 0) -> write req=2 (pass B)
 *   Phase 2: await pass B complete -> done==2 && img && tex (success) or done==3 (fail)
 *   On success/fail: store or log, clear request (req=0), reset phase for next folder.
 * The worker atomically clears req when claiming; poller must not gate on req. */
static void cw_poll_request(uint64_t base) {
    static int last_done = -1;
    static int phase = 0;         /* 0=await pass A, 1=settle, 2=await pass B */
    uint8_t hdr[0x30];
    if (phys_rw(base + CW_REQ_BASE, hdr, sizeof hdr, 0)) return;

    uint8_t req = hdr[0];         /* read but NOT used for gating */
    uint8_t done = hdr[1];
    uint16_t folder = *(uint16_t *)(hdr + 2);
    uint64_t img = 0, tex = 0;
    memcpy(&img, hdr + 0x20, 8);
    memcpy(&tex, hdr + 0x28, 8);

    /* Log transitions on done-change (debounced) */
    if (done != last_done) {
        lg("Radio cover: worker folder %u req=%u done=%u img=%llx tex=%llx", (unsigned)folder, (unsigned)req, (unsigned)done,
           (unsigned long long)img, (unsigned long long)tex);
        last_done = done;
    }

    /* Detect new request: done went back to 0 (cw_write_request_block writes done=0, req=1).
     * Reset phase so the next folder's request is picked up cleanly. */
    if (done == 0) {
        if (phase != 0) {
            lg("Radio cover: new request detected for folder %u (done=0), resetting phase", (unsigned)folder);
        }
        phase = 0;
        return;
    }

    switch (phase) {
    case 0: /* Await pass A complete: done==1 && img */
        if (done == 1 && img) {
            phase = 1;
            g_ic_t = now_ms();  /* Reuse g_ic_t for the settle timer */
            lg("Radio cover: pass A done for folder %u (img=%llx), entering settle (250ms)", (unsigned)folder, (unsigned long long)img);
        }
        /* done==2/3 with phase=0 shouldn't happen, but ignore and wait for done=0 reset */
        break;

    case 1: /* Settle: wait 250ms, then write req=2 (pass B) */
        if (now_ms() - g_ic_t >= 250) {
            cw_write_req_pass_b(base);
            phase = 2;
            last_done = -1;  /* Force log on next done change */
            lg("Radio cover: settle elapsed for folder %u, pass B (req=2) written", (unsigned)folder);
        }
        /* If worker already raced ahead to done=2/3 before settle elapsed, fall through to phase 2 logic */
        if (done >= 2) {
            phase = 2;
        }
        break;

    case 2: /* Await pass B complete: done==2 (success) or done==3 (fail) */
        if (done == 2 && img && tex) {
            uint64_t g = ic_check_tex(img, tex);
            if (g) {
                if (folder < FIC_MAX) {
                    g_fic_img[folder] = img;
                    g_fic_tex[folder] = g;
                    g_fic_ui[folder] = tex;
                    lg("Radio cover: worker built img=%llx tex=%llx grc=%llx for folder %u (pass B done)",
                       (unsigned long long)img, (unsigned long long)tex, (unsigned long long)g, (unsigned)folder);
                }
                /* Clear request for next folder */
                uint8_t clear_req = 0;
                phys_rw(base + CW_REQ_BASE, &clear_req, 1, 1);
                phase = 0;
                last_done = -1;
            } else {
                lg("Cover worker: texture validation failed for folder %u", (unsigned)folder);
                uint8_t clear_req = 0;
                phys_rw(base + CW_REQ_BASE, &clear_req, 1, 1);
                phase = 0;
                last_done = -1;
            }
        } else if (done == 3) {
            lg("Cover worker: build failed for folder %u (pass B)", (unsigned)folder);
            uint8_t clear_req = 0;
            phys_rw(base + CW_REQ_BASE, &clear_req, 1, 1);
            phase = 0;
            last_done = -1;
        }
        /* done==0/1: wait (done==0 handled at top, done==1 means worker hasn't finished pass B yet) */
        break;
    }
}

static void game_loop(pid_t pid, uint64_t base) {
    g_pid = pid; g_base = base; g_game = 1; g_cave = 0; g_mem_t = g_mem_p = 0;
    g_rv_last = -1;   /* new game: the rows start empty, put the saved values back */
    g_rc_state = 0; g_rc_stable = 0; g_rc_obj = 0; g_rc_play = 0; g_ri = 0; g_ri_target = 0xFFFF; g_ri_st = 0; g_ri_blank = 0; g_ri_stay = 0; g_hit_t = 0; g_hit_last = 0; g_kp_logged = 0; g_kp_repairs = 0; g_rw_cb = 0; g_rw_entry = -1; g_rw_det = 0; g_lbl_obj = 0; g_lbl_orig = 0; g_lbl_last[0] = 0; g_lbl_on = 0; g_ic = 0; g_ic_tex = 0; g_ic_orig = 0; g_ic_slot = 0; g_ic_img = 0; g_ri_iconkey = 0; g_ip = 0; g_ip_warned = 0; g_fic_i = 0; g_ip_pinned = 0; memset(g_fic_tex, 0, sizeof g_fic_tex); memset(g_fic_img, 0, sizeof g_fic_img); memset(g_fic_ui, 0, sizeof g_fic_ui); g_lbl_good = 0; g_lbl_lost = 0; g_lbl_rearms = 0; g_lbl_bad = 0; g_lbl_blips = 0; g_lbl_calls = 0; g_lbl_rearm_t = 0; g_lbl_live_t = 0; g_lbl_ran_t = 0; g_lbl_seen_t = 0;
    g_m3_shown_grc = 0; g_m3_last_t = 0; g_m3_count = 0; g_m3_order = 0; g_m3_aborted = 0; g_m3_restore_k = -1; g_m3_restore_t = 0;
    g_show_k = -1; g_show_art = -1; g_pub_k = -1;
    lv_reset(); memset(g_rbm, 0, sizeof g_rbm); g_rbm_dirty = 1; g_lv_mute = 0xFFFF; g_lv_blankhop = 0;
    for (;;) {
        int64_t t0 = now_ms();
        if (find_gta() != g_pid) break;
        own_tick();
        if (g_game) rows_tick();
        int alive = 1;
        int64_t fast_at = now_ms() + 250;
        for (int64_t wait; (wait = t0 + 1000 - now_ms()) > 0;) {   /* pad every 50 ms, rc_fast every 250 ms */
            usleep((useconds_t)(wait < 50 ? wait : 50) * 1000);
            if (proc_cr3(g_pid) != g_cr3) { alive = 0; break; }   /* game gone: never walk its freed page tables */
            rc_pad();
            ic_follow();
            if (g_game && g_rc_state == 2 && g_ri == 1) ri_label();   /* new song text within 50 ms (was 250 ms) */
            lv_tick();
            if (now_ms() >= fast_at) { fast_at = now_ms() + 250; rc_fast(); }
        }
        if (!alive) break;
    }
    /* Restore original wave player vtable slot (GenerateFrame) so shutdown audio
       teardown does not call our cave with bogus pointers. */
    if (g_cave) {
        uint64_t orig = g_base + RI_GENF;
        phys_rw(g_base + RI_VT, &orig, 8, 1);
        g_cave = 0;
    }
    g_game = g_cave = 0; g_mem_t = g_mem_p = 0; g_own = g_own_pending = 0;
    if (g_rc_play) { player_cmd("pause"); g_rc_play = 0; lg("Radio: game closed while Custom played: player pause"); }
    lg("GTA VI closed: waiting for the next launch");
}
/* game not running: wait for it (checked every 20 ms, as before, so Skip intro logos is in time) */
static pid_t wait_game(void) {
    int64_t next = 0;
    for (;;) {
        pid_t pid = find_gta();
        if (pid > 0) return pid;
        if (now_ms() >= next) { next = now_ms() + 1000; if (g_game) rows_tick(); }
        usleep(20000);
    }
}

/* patch the game that just started (or was already running); returns its eboot base, 0 = not reachable */
static uint64_t patch_game(pid_t pid, int n) {
    uint64_t base = 0;
    for (int i = 0; i < 4000 && !(base = eboot_base(pid)); i++) usleep(5000);
    for (int i = 0; i < 1000 && !(g_cr3 = proc_cr3(pid)); i++) usleep(10000);
    if (g_cr3) { int pri = phys_rw_init(pid); blg("patch_game: phys_rw_init rc=%d", pri); lg("patch_game: phys_rw_init rc=%d", pri); }
    lg("GTA pid %d base 0x%llx cr3 %llx", pid, (unsigned long long)base, (unsigned long long)g_cr3);
    if (!base || !g_cr3) { notify("could not reach the game"); return 0; }
    /* own memory block: made later by own_tick; patches that live in it are applied then */
    g_own = 0; g_own_pending = 1; g_own_try = 0; g_own_next_t = 0;

    int ok = 0, already = 0, skipped = 0, later = 0;
    int st[32];
    /* wait until the code is loaded: every group either original or already patched (max 60 s) */
    for (int t = 0; t < 3000; t++) {
        int ready = 1;
        for (int i = 0; i < n; i++) { if (!g_on[i] || (in_own(&GROUPS[i]) && !g_own)) continue; st[i] = group_state(base, &GROUPS[i]); if (st[i] == S_FAIL || st[i] == S_MIXED) ready = 0; }
        if (ready) break;
        usleep(20000);
    }

    /* R0: evaluate signatures now that the code pages are readable (the readiness loop
       above waited for our own group bytes). Never write before this gate. */
    sig_load(base);
    if (g_sig_state == SIG_STATE_DRIFT || g_sig_state == SIG_STATE_PARSE) {
        int off = 0;
        for (int i = 0; i < n; i++) if (GROUPS[i].l == gCRG) { g_on[i] = 0; off++; }
        lg("sig: version drift: %d radio group(s) disabled, no writes", off);
        notify("Custom radio disabled: game signature drift (%d/%d checks)", g_sig_passed, g_sig_checks);
        player_cmd("pause");
    }

    /* Check if any non-own-block patches need to be applied (i.e. we'll actually write eboot text) */
    int need_stop = 0;
    for (int i = 0; i < n; i++) {
        const struct pgroup *g = &GROUPS[i];
        if (!g_on[i]) continue;
        if (in_own(g)) continue;                    /* own-block patches applied later in own_tick */
        
        if (st[i] == S_DONE) continue;              /* already in place */
        if (st[i] != S_ORIG) continue;              /* will be skipped */
        need_stop = 1; break;
    }

    /* Stop the game while we patch eboot text to avoid racing with executing code.
       Guard: only stop if we actually have patches to apply, and only if the process isn't already stopped. */
    int stopped = 0;
    if (need_stop) {
        if (kill(pid, SIGSTOP) == 0) {
            stopped = 1;
            lg("patch_game: stopped game for eboot text patches");
        } else {
            lg("patch_game: SIGSTOP failed (errno %d), proceeding without stop", errno);
        }
    }

    for (int i = 0; i < n; i++) {
        const struct pgroup *g = &GROUPS[i];
        if (!g_on[i]) continue;
        if (in_own(g)) { lg("%s: later, once the game has started (own memory block)", g->name); later++; continue; }
        
        if (st[i] == S_ORIG) st[i] = group_state(base, g);   /* re-check: an earlier patch may share these bytes */
        if (st[i] == S_DONE) { lg("%s: already in place", g->name); already++; continue; }
        if (st[i] != S_ORIG) { lg("%s: SKIPPED (bytes are not 01.002.001 originals, state %d)", g->name, st[i]); skipped++; continue; }
        if (apply_group(base, g)) { skipped++; continue; }
        lg("%s: applied", g->name); ok++;
    }

    /* Resume the game if we stopped it */
    if (stopped) {
        kill(pid, SIGCONT);
        lg("patch_game: resumed game");
    }

    /* boot summary: log only (no on-screen notification) */
    lg("done: %d applied, %d already, %d skipped, %d later", ok, already, skipped, later);
    return base;
}

#include <sys/time.h>
int main(void) {
    struct sockaddr_in sa; int lock = socket(AF_INET, SOCK_DGRAM, 0);
    memset(&sa, 0, sizeof sa); sa.sin_family = AF_INET; sa.sin_port = htons(LOCK_PORT);
    sa.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (lock < 0 || bind(lock, (struct sockaddr *)&sa, sizeof sa)) { notify("already running"); return 1; }
    syscall(SYS_thr_set_name, -1, "vi-radio.elf");   /* distinct identity: payload managers must not see us as VI-Patch */
    mkdir(DIR_, 0777);          /* config / radio dir stay compatible with VI-Patch */
    mkdir(LOGDIR_, 0777);
    mkdir(DIR_ "/sigs", 0777);   /* R0: optional live table override */
    g_log = fopen(LOGDIR_ "/radio.log", "w");
    blocklog_open();
    lg("VI-Radio v%s (%s) fw %08x", VI_RADIO_VERSION, VI_RADIO_STEP, kernel_get_fw_version());

    int ng = sizeof GROUPS / sizeof GROUPS[0];
    load_config(ng);
    radio_only_config(ng);
    for (int i = 0; i < ng; i++) lg("%s=%d", GROUPS[i].name, g_on[i]);
    player_start();                          /* radio player (own process), when music exists */
    player_cmd("pause");                     /* an already running player may still be playing */

    /* stays running until the console is turned off or rest mode ends the process: every GTA VI launch is
       patched again */
    pid_t pid = find_gta();
    if (pid < 0) notify("ready. Start GTA VI now.");
    for (;;) {
        if (pid < 0) {
            pid = wait_game();
            load_config(ng);                 /* the game just started: read vi-radio.txt again (edited while we waited) */
            radio_only_config(ng);
            for (int i = 0; i < ng; i++) lg("now %s=%d", GROUPS[i].name, g_on[i]);
            player_restart();                /* rescan: music added / USB plugged in while we waited */
        }
        uint64_t base = patch_game(pid, ng);
        game_loop(pid, base);
        pid = -1;
    }
}

