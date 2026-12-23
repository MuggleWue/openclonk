/*
 * OpenClonk, http://www.openclonk.org
 *
 * Copyright (c) 2014-2017, The OpenClonk Team and contributors
 *
 * Distributed under the terms of the ISC license; see accompanying file
 * "COPYING" for details.
 *
 * "Clonk" is a registered trademark of Matthes Bender, used with permission.
 * See accompanying file "TRADEMARK" for details.
 *
 * To redistribute this file separately, substitute the full license texts
 * for the above references.
 */
#include "C4Include.h"
#include "c4group/C4Language.h"
#include "player/C4Achievement.h"

#include "c4group/C4Components.h"
#include "graphics/C4FacetEx.h"

/* C4AchievementGraphics */

C4AchievementGraphics::~C4AchievementGraphics() = default;

bool C4AchievementGraphics::Init(C4Group &File)
{
	// Collect all graphics matching achievement filename first, because loading them searches the group, too.
	// They are registered without the leading "Achv" part and without the scale of high-resolution versions ("Done.4").
	std::map<std::string, std::string> files;
	std::string FileName;
	const int32_t id_offset = SCharPos('*', C4CFN_Achievements); assert(id_offset>=0);
	File.ResetSearch();
	while (File.FindNextEntry(C4CFN_Achievements, &FileName))
	{
		std::string name(FileName);
		RemoveExtension(&name);
		name.erase(0, id_offset);
		const size_t scale_pos = name.rfind('.');
		if (scale_pos != std::string::npos) name.erase(scale_pos);
		files[name] = std::string(C4CFN_Achievements).replace(id_offset, 1, name);
	}
	for (const auto &file : files)
	{
		// This takes the version with the highest resolution. With mipmaps, because most screens show it much smaller.
		auto new_fct = std::make_unique<C4FacetSurface>();
		if (!new_fct->Load(File, file.second.c_str(), C4FCT_Height, C4FCT_Full, false, C4SF_MipMap))
		{
			LogF(LoadResStr("IDS_PRC_NOGFXFILE"), file.second.c_str(), LoadResStr("IDS_ERR_NOFILE"));
			return false;
		}
		// Replaces an existing file with the same name.
		Graphics[file.first] = std::move(new_fct);
	}
	// done. success no matter how many files were loaded.
	return true;
}

bool C4AchievementGraphics::Init(C4GroupSet &Files)
{
	int32_t idNewGrp=0;
	C4Group *pGrp = Files.FindEntry(C4CFN_Achievements, nullptr, &idNewGrp);
	if (!pGrp) return true; // no achievement gfx. That's OK.
	if (idNewGrp == idGrp) return true; // no update
	idGrp = idNewGrp;
	// OK, load from this group
	return Init(*pGrp);
}

void C4AchievementGraphics::Clear()
{
	Graphics.clear();
	idGrp = 0;
}

C4FacetSurface *C4AchievementGraphics::FindByName(const char *name) const
{
	auto i = Graphics.find(name);
	if (i != Graphics.end()) return i->second.get(); else return nullptr;
}
