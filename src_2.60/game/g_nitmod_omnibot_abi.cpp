/*
 * Out of line definitions of the IEngineInterface debug helpers.
 *
 * The original 2.3.5 qagame exports
 *
 *   _ZN16IEngineInterface9DebugLineEPKfS1_RK7obColorf
 *   _ZN16IEngineInterface11DebugRadiusEPKffRK7obColorf
 *
 * as regular members of the interface.  While the default bodies were
 * defined in the header, the compiler inlined them, the two symbols
 * disappeared from the module's dynamic symbol table and an external
 * consumer (the Omni-bot library, a side loading tool) could no longer
 * resolve them by name.  The interface itself is unchanged: ETInterface
 * still overrides both members, so the vtable layout is identical.
 */

#include "IEngineInterface.h"

bool IEngineInterface::DebugLine(const float _start[3], const float _end[3], const obColor &_color, float _time)
{
	_start;
	_end;
	_color;
	_time;
	return false;
}

bool IEngineInterface::DebugRadius(const float _pos[3], const float _radius, const obColor &_color, float _time)
{
	_pos;
	_radius;
	_color;
	_time;
	return false;
}
