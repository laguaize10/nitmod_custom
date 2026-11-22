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

#elif defined( _WIN32 )

/* Version Windows : meme fichier crash_<port>_<map>_<date>.log.
 * Les adresses sont donnees sous la forme module+decalage : le decalage
 * sert a retrouver la fonction fautive avec addr2line. */

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <time.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>

static LPTOP_LEVEL_EXCEPTION_FILTER crashPrevFilter;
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

/* module+decalage d'une adresse */
static void CrashLogAddress( const char *label, DWORD_PTR addr ) {
        HMODULE mod = NULL;
        char path[MAX_PATH];
        const char *base;

        if ( GetModuleHandleExA( GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                 GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                 (LPCSTR)addr, &mod ) && mod &&
             GetModuleFileNameA( mod, path, sizeof( path ) ) ) {
                base = strrchr( path, '\\' );
                base = base ? base + 1 : path;
                CrashLogPrintf( "%s 0x%p  %s+0x%lx\n", label, (void *)addr, base,
                                (unsigned long)( addr - (DWORD_PTR)mod ) );
        } else {
                CrashLogPrintf( "%s 0x%p  (module inconnu)\n", label, (void *)addr );
        }
}

static LONG WINAPI CrashFilter( EXCEPTION_POINTERS *ep ) {
        char name[MAX_QPATH], map[MAX_QPATH], stamp[32], port[16], host[MAX_QPATH];
        time_t now;
        DWORD_PTR frame, next;
        int i;

        if ( crashBusy || !ep || !ep->ExceptionRecord || !ep->ContextRecord ) {
                return crashPrevFilter ? crashPrevFilter( ep ) : EXCEPTION_CONTINUE_SEARCH;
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
        CrashLogPrintf( "Version: %s Windows\n", GAMEVERSION );
        CrashLogPrintf( "Map: %s\n", map );
        CrashLogPrintf( "Server: %s (port %s)\n", host, port );
        CrashLogPrintf( "Omnibot: %i\n", trap_Cvar_VariableIntegerValue( "omnibot_enable" ) );
        CrashLogPrintf( "NumEntities: %d\n", level.num_entities );
        CrashLogPrintf( "Exception code: 0x%08lx\n", (unsigned long)ep->ExceptionRecord->ExceptionCode );
        if ( ep->ExceptionRecord->ExceptionCode == EXCEPTION_ACCESS_VIOLATION &&
             ep->ExceptionRecord->NumberParameters >= 2 ) {
                CrashLogPrintf( "Access violation: %s address 0x%p\n",
                                ep->ExceptionRecord->ExceptionInformation[0] ? "writing" : "reading",
                                (void *)ep->ExceptionRecord->ExceptionInformation[1] );
        }
        CrashLogAddress( "Faulting instruction:", (DWORD_PTR)ep->ExceptionRecord->ExceptionAddress );

#ifdef _WIN64
        CrashLogPrintf( "Rip=%p Rsp=%p Rbp=%p\n", (void *)ep->ContextRecord->Rip,
                        (void *)ep->ContextRecord->Rsp, (void *)ep->ContextRecord->Rbp );
        frame = (DWORD_PTR)ep->ContextRecord->Rbp;
#else
        CrashLogPrintf( "Eip=%p Esp=%p Ebp=%p Eax=%p\n", (void *)ep->ContextRecord->Eip,
                        (void *)ep->ContextRecord->Esp, (void *)ep->ContextRecord->Ebp,
                        (void *)ep->ContextRecord->Eax );
        frame = (DWORD_PTR)ep->ContextRecord->Ebp;
#endif

        /* pile d'appels en suivant la chaine des cadres (best effort) */
        CrashLogPrintf( "Backtrace:\n" );
        for ( i = 0; i < 32 && frame; i++ ) {
                if ( IsBadReadPtr( (void *)frame, 2 * sizeof( DWORD_PTR ) ) ) {
                        break;
                }
                next = ( (DWORD_PTR *)frame )[0];
                {
                        char label[16];
                        Com_sprintf( label, sizeof( label ), "(%d)", i );
                        CrashLogAddress( label, ( (DWORD_PTR *)frame )[1] );
                }
                if ( next <= frame ) {
                        break;
                }
                frame = next;
        }
        CrashLogPrintf( "-8<--------------------------------->8-\n\n" );
        if ( crashFile ) {
                trap_FS_FCloseFile( crashFile );
                crashFile = 0;
        }
        /* on rend la main : le plantage est ensuite traite par le moteur */
        return crashPrevFilter ? crashPrevFilter( ep ) : EXCEPTION_CONTINUE_SEARCH;
}

void G_NITMOD_EnableCrashLog( void ) {
        if ( crashInstalled ) {
                return;
        }
        crashBusy = 0;
        crashPrevFilter = SetUnhandledExceptionFilter( CrashFilter );
        crashInstalled = 1;
}

void G_NITMOD_DisableCrashLog( void ) {
        if ( !crashInstalled ) {
                return;
        }
        SetUnhandledExceptionFilter( crashPrevFilter );
        crashInstalled = 0;
}

#else

void G_NITMOD_EnableCrashLog( void ) {}
void G_NITMOD_DisableCrashLog( void ) {}

#endif
