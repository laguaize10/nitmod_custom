/* Reconstruit depuis G_shrubbot_duration (@001cfaf0), nitmod 2.3.5 x86_64. */
#include <string.h>
#include "g_admin_sdk.h"

/* durée en secondes -> texte. Le paramètre est non signé : une valeur négative (ban permanent : expires = 0, donc
   0 - maintenant) ou supérieure à 50 ans donne "PERMANENT". */
void G_shrubbot_duration(unsigned int s, char *buf, int size)
{
    if (s > 1576800000u) {                 /* 0x5dfc0f00 : 50 ans */
        Q_strncpyz(buf, "PERMANENT", size);
    } else if (s >= 31536000u) {           /* 365 jours */
        Com_sprintf(buf, size, "%d years", (int)s / 31536000);
    } else if (s >= 2592000u) {            /* 30 jours */
        Com_sprintf(buf, size, "%i months", (int)s / 2592000);
    } else if (s >= 604800u) {             /* 7 jours */
        Com_sprintf(buf, size, "%i weeks", (int)s / 604800);
    } else if (s >= 86400u) {
        Com_sprintf(buf, size, "%i days", (int)s / 86400);
    } else if (s >= 3600u) {
        Com_sprintf(buf, size, "%i hours", (int)s / 3600);
    } else if (s >= 60u) {
        Com_sprintf(buf, size, "%i mins", (int)s / 60);
    } else {
        Com_sprintf(buf, size, "%i secs", (int)s);
    }
}
