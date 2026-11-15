/*
 * Original Nitmod 2.3.5 BG_ClipVelocity (shared bg function present in all
 * three modules). Reconstructed from the split exports.
 */
#include "q_shared.h"

void BG_ClipVelocity( vec3_t in, vec3_t normal, vec3_t out, float overbounce ) {
	float backoff;
	float change;
	int i;

	backoff = DotProduct( in, normal );

	if ( backoff < 0 ) {
		backoff *= overbounce;
	} else {
		backoff /= overbounce;
	}

	for ( i = 0; i < 3; i++ ) {
		change = normal[i] * backoff;
		out[i] = in[i] - change;
	}
}
