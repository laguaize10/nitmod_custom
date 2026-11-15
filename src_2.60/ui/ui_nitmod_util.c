/*
 * Helpers recovered from the original Nitmod 2.3.5 ui binary.
 */
#include "ui_local.h"
#include "../game/q_shared.h"
#include "../game/bg_public.h"

void nitrox_ClampFloat( float *value, float minimum, float maximum ) {
	float f;
	if(!value) return;
	f = *value;
	if(f < minimum) { *value = minimum; f = minimum; }
	if(maximum < f) { *value = maximum; }
}

void nitrox_ClampInt( int *value, float minimum, float maximum ) {
	float f;
	if(!value) return;
	f = (float)*value;
	if(f < minimum) { *value = (int)minimum; f = (float)(int)minimum; }
	if(maximum < f) { *value = (int)maximum; }
}

void nitrox_stripLeadingSpaces( char *text ) {
	char c;
	char *p;
	if(!text) return;
	c = *text;
	p = text;
	while(c == ' ') { p++; c = *p; }
	while(c != '\0') { p++; *text = c; text++; c = *p; }
	*text = '\0';
}

char *ConcatArgs( int start ) {
	int		i, tlen;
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

char *escape_string( const char *string ) {
	static char	*buf = NULL;
	static size_t	bufsize = 0;
	static const char hex[] = "0123456789ABCDEF";
	const char	*in;
	char		*out;
	size_t		len;

	if ( !string ) {
		return "";
	}

	len = strlen( string );
	if ( !buf || bufsize < len * 3 + 1 ) {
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

void unescape_string( char *string ) {
	char	*in, *out;
	char	code[3];

	if ( !string ) {
		return;
	}
	if ( strlen( string ) < 3 || !strchr( string, '=' ) ) {
		return;
	}

	in = out = string;
	while ( *in ) {
		if ( *in == '=' && in[1] && in[2] &&
			strchr( "23456789ABCDEF", in[1] ) &&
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
