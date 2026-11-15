/* Shared wire-level constants for recovered Nitmod extensions.  This header
 * intentionally has no engine dependency: it is the qagame/cgame/ui contract. */

#ifndef NITMOD_PROTOCOL_H
#define NITMOD_PROTOCOL_H

/* Strict nonnegative decimal fields. Failure leaves output unchanged.
 * Capabilities use the full unsigned range; indices fit a signed int. */
int NITMOD_ParseProtocolUnsigned( const char *text, unsigned int *value );
int NITMOD_ParseProtocolInteger( const char *text, int *value );
/* Signed decimal snapshots may contain negative team scores and settings. */
int NITMOD_ParseProtocolSigned( const char *text, int *value );
/* Original 32-bit strtol(base10): whitespace/sign and numeric prefixes,
 * invalid input ->0, range overflow saturates to signed32. For recovered
 * Cvar/configstring consumers only; reliable wire parsers remain strict. */
int NITMOD_ParseOriginalDecimal32( const char *text );
/* Finite decimal float; no whitespace, hexadecimal, NaN or infinity. */
int NITMOD_ParseProtocolFloat( const char *text, float *value );
/* Original uppercase =XX text codec. Encoding requires distinct buffers;
 * failure leaves destination unchanged. Decoding is in-place, single-pass. */
int NITMOD_EncodeText( const char *text, char *output, int capacity );
void NITMOD_DecodeText( char *text );
/* Canonical original text commands; NULL for unrelated console commands. */
const char *NITMOD_ChatCommand( const char *command );
int NITMOD_TextNeedsEncoding( const char *text );
/* Atomic reliable-command construction. Rejects quotes/control characters. */
int NITMOD_BuildChatCommand( const char *command, const char *text,
                           char *output, int capacity );

#define NITMOD_MAX_CONFIGSTRINGS 655
#define NITMOD_CONFIGSTRING_CHARS 1018 /* original qagame slot size (0x3fa) */
#define NITMOD_CONFIGSTRING_COMMAND "ncs"
#define NITMOD_CAPABILITIES_COMMAND "nitcap"
#define NITMOD_CAPABILITIES_ACK_COMMAND "nitcaps"

#define NITMOD_PROTOCOL_VERSION 1

#define NITMOD_FEATURE_NCS             ( 1u << 0 )
#define NITMOD_FEATURE_CHARGE_TIMES    ( 1u << 1 )
#define NITMOD_FEATURE_SIMPLE_CS       ( 1u << 2 )
#define NITMOD_FEATURE_OBJECTIVES      ( 1u << 3 )
#define NITMOD_FEATURE_FIRETEAMS       ( 1u << 4 )
#define NITMOD_FEATURE_WEB_BRIDGE      ( 1u << 5 )
#define NITMOD_FEATURE_TEAM_SCORES     ( 1u << 6 )
#define NITMOD_FEATURE_MAP_END_STATS   ( 1u << 7 )
#define NITMOD_FEATURE_SPREE_EVENTS    ( 1u << 8 )
#define NITMOD_FEATURE_HIT_SOUNDS       ( 1u << 9 )
#define NITMOD_FEATURE_WEAPON_MESSAGES  ( 1u << 10 )
/* Preference transport only; does not advertise recovered reload gameplay. */
#define NITMOD_FEATURE_RELOAD_PREFS      ( 1u << 11 )
#define NITMOD_FEATURE_SHOVE_SOUND       ( 1u << 12 )
#define NITMOD_FEATURE_CLASS_HEALTH      ( 1u << 13 )
/* kd0/kd1 after score pages and immediate "fu" refresh. */
#define NITMOD_FEATURE_SCORE_KD          ( 1u << 14 )
/* Server spawn supports the recovered six-slot class primary lists. */
#define NITMOD_FEATURE_CLASS_PRIMARIES   ( 1u << 15 )
#define NITMOD_FEATURE_PACK_CHARGE       ( 1u << 16 )
/* sf0/sf1 carry original ready/bot/mute bits without changing ET score rows. */
#define NITMOD_FEATURE_SCORE_FLAGS       ( 1u << 17 )
/* Native full-width companion for the original five live HUD counters. */
#define NITMOD_FEATURE_HUD_STATS         ( 1u << 18 )

/* Map vote list (immaplist/imvotetally) shown on the intermission page. */
#define NITMOD_FEATURE_MAP_VOTE          ( 1u << 19 )

/* Complete original ncp/SrvMsgs table; out-of-range reasons return NULL. */
const char *NITMOD_ServerMessageText(int reason);
const char *NITMOD_WeaponLimitText( int reason );

/* Recovered Nit_HitSound eventParm values. */
#define NITMOD_HIT_SOUND_TEAM 3
#define NITMOD_HIT_SOUND_HEAD 4

#define NITMOD_FEATURES_CLIENT ( NITMOD_FEATURE_MAP_VOTE | NITMOD_FEATURE_NCS | NITMOD_FEATURE_CHARGE_TIMES | \
	NITMOD_FEATURE_SIMPLE_CS | NITMOD_FEATURE_OBJECTIVES | NITMOD_FEATURE_FIRETEAMS | \
	NITMOD_FEATURE_TEAM_SCORES | NITMOD_FEATURE_MAP_END_STATS | NITMOD_FEATURE_SPREE_EVENTS | \
	NITMOD_FEATURE_HIT_SOUNDS | NITMOD_FEATURE_WEAPON_MESSAGES | NITMOD_FEATURE_RELOAD_PREFS | NITMOD_FEATURE_SHOVE_SOUND | \
	NITMOD_FEATURE_CLASS_HEALTH | NITMOD_FEATURE_SCORE_KD | NITMOD_FEATURE_CLASS_PRIMARIES | NITMOD_FEATURE_PACK_CHARGE | NITMOD_FEATURE_SCORE_FLAGS | NITMOD_FEATURE_HUD_STATS )
#define NITMOD_FEATURES_SERVER NITMOD_FEATURES_CLIENT

/* Recovered extended-configstring layout; this differs from native ET CS. */
#define NITMOD_NCS_MODELS       0
#define NITMOD_NCS_MODEL_COUNT  256
#define NITMOD_NCS_SOUNDS       ( NITMOD_NCS_MODELS + NITMOD_NCS_MODEL_COUNT )
#define NITMOD_NCS_SOUND_COUNT  256
#define NITMOD_NCS_SHADERS      ( NITMOD_NCS_SOUNDS + NITMOD_NCS_SOUND_COUNT )
#define NITMOD_NCS_SHADER_COUNT 32
#define NITMOD_NCS_SHADERSTATE  ( NITMOD_NCS_SHADERS + NITMOD_NCS_SHADER_COUNT )
#define NITMOD_NCS_SKINS        ( NITMOD_NCS_SHADERSTATE + 1 )
#define NITMOD_NCS_SKIN_COUNT   64
#define NITMOD_NCS_OBJECTIVES    ( NITMOD_NCS_SKINS + NITMOD_NCS_SKIN_COUNT )
#define NITMOD_NCS_OBJECTIVE_COUNT 18
#define NITMOD_NCS_SPAWNS        ( NITMOD_NCS_OBJECTIVES + NITMOD_NCS_OBJECTIVE_COUNT )
#define NITMOD_NCS_SPAWN_COUNT   16
#define NITMOD_NCS_FIRETEAMS     ( NITMOD_NCS_SPAWNS + NITMOD_NCS_SPAWN_COUNT )
#define NITMOD_NCS_FIRETEAM_COUNT 12

#endif
