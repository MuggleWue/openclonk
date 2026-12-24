/* One part of the landscape for each scene, 70 map pixels (280 landscape pixels) wide */

#include Library_Map

protected func InitializeMap(proplist map)
{
	map->Resize(840, 60);
	Ground(map, 0, 26, 840);
	// Jump: a ledge
	Ground(map, 70 * 1 + 32, 21, 38);
	// Climb: a cliff
	Ground(map, 70 * 2 + 37, 16, 33);
	return true;
}

private func Ground(proplist map, int x, int y, int wdt)
{
	map->Draw("Earth", {Algo = MAPALGO_Rect, X = x, Y = y, Wdt = wdt, Hgt = 60 - y});
	map->Draw("Earth-earth_root", {Algo = MAPALGO_Rect, X = x, Y = y, Wdt = wdt, Hgt = 1});
	return;
}
