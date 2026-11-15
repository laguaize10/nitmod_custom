/* Nit_SecureShrubEnabled (@00217ae0), nitmod 2.3.5 x86_64 : verifie Ghidra + binaire.
   Vrai si g_secureShrubPassword n'est ni vide ni "none" (chaine de 5 octets "none\0" a 0x2404fc). */
#include <string.h>
#include "g_local.h"

int Nit_SecureShrubEnabled(void)
{
    char pw[256];
    G_NITMOD_LegacyCvarString("g_secureShrubPassword", pw, sizeof(pw), "");
    return pw[0] != '\0' && strcmp(pw, "none") != 0;
}
