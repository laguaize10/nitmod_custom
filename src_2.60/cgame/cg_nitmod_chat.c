/*
 * Command-line helpers recovered from the original Nitmod 2.3.5 cgame
 * binary. The original links its own copy of each of these into the module
 * (ConcatArgs 0x128900, need_escape 0xe57c0, escape_string 0xe5800,
 * unescape_string 0xe5910), so the cgame module keeps its own copies rather
 * than sharing the game module's.
 */
#include "cg_local.h"

/*
=================
ConcatArgs

Original ConcatArgs @ 0x128900: joins trap_Argv(start..argc-1) with single
spaces into one static 1024-byte buffer. A token that would push the result
past 0x3fe bytes ends the loop, leaving the text collected so far.
=================
*/
char *ConcatArgs( int start ) {
	int		i, c, tlen;
	static char line[MAX_STRING_CHARS];
	int		len = 0;
	char	arg[MAX_STRING_CHARS];

	if ( start >= trap_Argc() ) {
		return "";
	}

	for ( i = start; i < trap_Argc(); i++ ) {
		if ( i != start ) {
			line[len++] = ' ';
		}

		trap_Argv( i, arg, sizeof( arg ) );
		tlen = strlen( arg );
		if ( len + tlen >= MAX_STRING_CHARS - 1 ) {
			break;
		}
		memcpy( line + len, arg, tlen );
		len += tlen;
	}

	line[len] = 0;

	return line;
}

/*
=================
need_escape

Original need_escape @ 0xe57c0: true when the text contains '%', '=' or a
byte above '~' (0x7e).
=================
*/
int need_escape( const char *s ) {
	if ( !s ) {
		return 0;
	}
	while ( *s ) {
		if ( *s == '%' || *s == '=' || (unsigned char)*s > '~' ) {
			return 1;
		}
		s++;
	}
	return 0;
}

/*
=================
escape_string

Original escape_string @ 0xe5800: rewrites every '%', '=' or byte above '~'
as '=' followed by two upper-case hex digits. The result lives in a static
buffer that grows to strlen(input) * 3 + 1.
=================
*/
char *escape_string( const char *string ) {
	static char	*buf = NULL;
	static size_t	bufsize = 0;
	static const char hex[] = "0123456789ABCDEF";
	const char	*in;
	char		*out;
	size_t		len;

	len = strlen( string );
	if ( !buf || bufsize < len * 3 ) {
		free( buf );
		bufsize = len * 3 + 1;
		buf = calloc( bufsize, 1 );
	}

	in = string;
	out = buf;
	while ( *in ) {
		if ( *in == '%' || *in == '=' || (unsigned char)*in > '~' ) {
			*out++ = '=';
			*out++ = hex[((unsigned char)*in) >> 4];
			*out++ = hex[((unsigned char)*in) & 0xf];
		} else {
			*out++ = *in;
		}
		in++;
	}
	*out = 0;

	return buf;
}

/*
=================
unescape_string

Original unescape_string @ 0xe5910: reverses escape_string in place. '='
followed by two hex digits is replaced by the byte they encode; anything
else is copied unchanged.
=================
*/
void unescape_string( char *string ) {
	char	*in, *out;
	char	code[3];

	if ( strlen( string ) < 3 || !strchr( string, '=' ) ) {
		return;
	}

	in = out = string;
	while ( *in ) {
		if ( *in == '=' && strchr( "23456789ABCDEF", in[1] ) &&
			strchr( "0123456789ABCDEF", in[2] ) ) {
			code[0] = in[1];
			code[1] = in[2];
			code[2] = 0;
			*out = (char)strtol( code, NULL, 16 );
			in += 2;
		} else {
			*out = *in;
		}
		in++;
		out++;
	}
	*out = 0;
}
