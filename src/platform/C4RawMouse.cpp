/*
 * OpenClonk, http://www.openclonk.org
 *
 * Copyright (c) 2026, The OpenClonk Team and contributors
 *
 * Distributed under the terms of the ISC license; see accompanying file
 * "COPYING" for details.
 */

#include "C4Include.h"
#include "platform/C4RawMouse.h"

std::unique_ptr<C4RawMouse> C4RawMouse::Create(C4MultiMouse &)
{
	return {};
}

