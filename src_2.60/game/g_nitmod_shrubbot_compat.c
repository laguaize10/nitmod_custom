/*
 * g_nitmod_shrubbot_compat.c
 *
 * Reconstruction of the original shrubbot / nitrox helper API that the
 * 2.3.5 binary exports and that the reconstructed command handlers call.
 *
 * The upstream ET:Legacy tree that this reconstruction is based on does not
 * contain any of these symbols; they exist only in the original
 * `qagame.mp.x86_64.so`.  Every function below was recovered from the
 * original binary (Ghidra decompilation in
 * `nitmod_out/split/qagame/` plus the disassembly of `qagame.mp.x86_64.so`)
 * and is re-implemented here on top of the rebuild's own admin/mute helpers.
 *
 * Original symbol -> original address (qagame.mp.x86_64.so):
 *   G_shrubbot_print            0x0d10a0
 *   G_shrubbot_print.part.8     0x0cc190
 *   G_shrubbot_print_chat       0x0d0d00
 *   G_shrubbot_mute_check       0x0cff10
 *   G_shrubbot_cmd_check        0x0d10f0
 *   nitrox_CheckPermission      0x1e4460
 *   nitrox_CheckCommandPermission 0x1e4530
 */

#include "g_local.h"
#include "g_nitmod_admin.h"

/* nitrox_CheckPermission / nitrox_CheckCommandPermission : maintenant dans g_admin_check.c */

/*
 * Original G_shrubbot_print 0x0d10a0.
 *
 *   if (ent) trap_SendServerCommand(ent-g_entities, va("print \"%s\"", msg));
 *   else      G_shrubbot_print.part_8(msg);
 *
 * `.part.8` (0x0cc190) decolors the string and prints it to the server
 * console.
 */
void G_shrubbot_print_part_8(const char *msg) {
	char clean[1024];

	if(!msg) return;
	DecolorString(msg, clean);
	G_Printf("%s", clean);
}

/* G_shrubbot_print : maintenant dans g_admin_print.c */

/*
 * Original G_shrubbot_print_chat 0x0d0d00: sends the text to the client as
 * one or more `chat "..." -2` commands, split on newlines.
 */
/* G_shrubbot_print_chat : maintenant dans g_admin_print.c */

/*
 * Original G_shrubbot_mute_check 0x0cff10 (and .part.6 0x0cbf00).
 *
 * The original walks the global mute list and expires stale entries; the
 * rebuild keeps the mute state on the client record, so the query reduces to
 * the rebuild's own muted flag.
 */
qboolean G_shrubbot_mute_check(gentity_t *ent) {
	if(!ent || !ent->client) return qfalse;
	return G_NITMOD_ClientMuted(ent) ? qtrue : qfalse;
}

/*
 * Original G_shrubbot_cmd_check 0x0d10f0: resolves the custom/admin command
 * table.  The rebuild dispatches those commands from the admin module
 * itself, so this entry point only has to report "not handled here".
 */
/* G_shrubbot_cmd_check : maintenant dans g_admin_dispatch.c */

/*
 * Original ClientIsFlooding 0x79df0.
 */
qboolean ClientIsFlooding(gentity_t *ent, int type) {
	(void)type;
	return G_NITMOD_ClientIsFlooding(ent);
}

/*
 * Original nitmod_cp 0x117b40.
 *
 *   if (ent) trap_SendServerCommand(ent-g_entities, va("ncp %i", reason));
 *   else     trap_SendServerCommand(-1,                 va("ncp %i", reason));
 *
 * The original passes the reason in %esi and enters va() with an empty
 * variadic argument list; on x86-64 the value is still read out of the
 * register save area, so the emitted text is "ncp <reason>".  0x38 (56) is
 * the "no permission for private messages" code.
 */
void nitmod_cp(gentity_t *ent, int reason) {
	int clientNum = ent ? (int)(ent - g_entities) : -1;
	trap_SendServerCommand(clientNum, va("ncp %i", reason));
}
