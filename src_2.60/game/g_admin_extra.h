#ifndef G_ADMIN_EXTRA_H
#define G_ADMIN_EXTRA_H
/* Commandes admin ajoutees (ss, map, bots, vpn) : hors de la table de 78 entrees. */
int G_extra_count(void);
const char *G_extra_name(int i);
const char *G_extra_desc(int i);
const char *G_extra_syntax(int i);
int G_extra_allowed(gentity_t *ent, const char *name);
int G_extra_run(gentity_t *ent, const char *name, int skiparg);
#endif
