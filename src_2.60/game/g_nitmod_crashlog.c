/* Journal de plantage : crash_<map>_<date>.log (reconstruit d'apres l'original) */
#define _GNU_SOURCE
#include "g_local.h"

#if defined( __linux__ ) && defined( __GLIBC__ )

#include <signal.h>
#include <execinfo.h>
#include <time.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>

static const int crashSignals[] = { SIGSEGV, SIGILL, SIGFPE, SIGBUS };
#define NUM_CRASH_SIGNALS ( (int)( sizeof( crashSignals ) / sizeof( crashSignals[0] ) ) )

static struct sigaction crashOld[NUM_CRASH_SIGNALS];
static fileHandle_t crashFile;
static int crashInstalled;
static int crashBusy;

static void CrashLogPrintf( const char *fmt, ... ) {
	char text[900], line[1024];
	va_list ap;
	int sec = level.time / 1000;

	va_start( ap, fmt );
	Q_vsnprintf( text, sizeof( text ), fmt, ap );
	va_end( ap );
	Com_sprintf( line, sizeof( line ), "%i:%02i %s", sec / 60, sec % 60, text );
	G_Printf( "%s", line );
	if ( crashFile ) {
		trap_FS_Write( line, strlen( line ), crashFile );
	}
}

static void CrashRestoreOld( void ) {
	int i;
	for ( i = 0; i < NUM_CRASH_SIGNALS; i++ ) {
		sigaction( crashSignals[i], &crashOld[i], NULL );
	}
}

static void CrashHandler( int sig, siginfo_t *info, void *ctx ) {
	char name[MAX_QPATH], map[MAX_QPATH], stamp[32], port[16], host[MAX_QPATH];
	void *frames[64];
	char **symbols;
	time_t now;
	int n, i;

	(void)ctx;
	/* un 2e plantage ira au gestionnaire d'origine du moteur */
	CrashRestoreOld();
	if ( crashBusy ) {
		return;
	}
	crashBusy = 1;

	time( &now );
	strftime( stamp, sizeof( stamp ), "%m-%d-%y_%H-%M-%S", localtime( &now ) );
	trap_Cvar_VariableStringBuffer( "mapname", map, sizeof( map ) );
    trap_Cvar_VariableStringBuffer( "net_port", port, sizeof( port ) );
    trap_Cvar_VariableStringBuffer( "sv_hostname", host, sizeof( host ) );
	Com_sprintf( name, sizeof( name ), "crash_%s_%s_%s.log", port, map, stamp );
	trap_FS_FOpenFile( name, &crashFile, FS_APPEND_SYNC );

	CrashLogPrintf( "-8<------- Crash Information ------->8-\n" );
	CrashLogPrintf( "Version: %s Linux\n", GAMEVERSION );
	CrashLogPrintf( "Map: %s\n", map );
    CrashLogPrintf( "Server: %s (port %s)\n", host, port );
	CrashLogPrintf( "Omnibot: %i\n", trap_Cvar_VariableIntegerValue( "omnibot_enable" ) );
	CrashLogPrintf( "NumEntities: %d\n", level.num_entities );
	CrashLogPrintf( "Signal: %s (%d)\n", strsignal( sig ), sig );
	if ( info ) {
		CrashLogPrintf( "Faulting Memory Ref/Instruction: %p\n", info->si_addr );
	}
	n = backtrace( frames, 64 );
	symbols = backtrace_symbols( frames, n );
	CrashLogPrintf( "Stack frames: %d entries\n", n );
	CrashLogPrintf( "Backtrace:\n" );
	for ( i = 0; i < n; i++ ) {
		CrashLogPrintf( "(%d) %s\n", i, symbols ? symbols[i] : "?" );
	}
	CrashLogPrintf( "-8<--------------------------------->8-\n\n" );
	if ( crashFile ) {
		trap_FS_FCloseFile( crashFile );
		crashFile = 0;
	}
	/* on rend la main : le plantage se reproduit et le moteur le traite */
}

void G_NITMOD_EnableCrashLog( void ) {
	struct sigaction act;
	int i;

	if ( crashInstalled ) {
		return;
	}
	memset( &act, 0, sizeof( act ) );
	act.sa_sigaction = CrashHandler;
	sigemptyset( &act.sa_mask );
	act.sa_flags = SA_SIGINFO;
	for ( i = 0; i < NUM_CRASH_SIGNALS; i++ ) {
		sigaction( crashSignals[i], &act, &crashOld[i] );
	}
	crashInstalled = 1;
}

void G_NITMOD_DisableCrashLog( void ) {
	if ( !crashInstalled ) {
		return;
	}
	CrashRestoreOld();
	crashInstalled = 0;
}

#else

void G_NITMOD_EnableCrashLog( void ) {}
void G_NITMOD_DisableCrashLog( void ) {}

#endif
