#include Library_Map

protected func InitializeMap(proplist map)
{
	map->Resize(160, 90);
	map->Draw("Earth", {Algo = MAPALGO_Rect, X = 0, Y = 55, Wdt = 160, Hgt = 35});
	map->Draw("Rock", {Algo = MAPALGO_Rect, X = 0, Y = 75, Wdt = 160, Hgt = 15});
	map->Draw("Granite", {Algo = MAPALGO_Rect, X = 0, Y = 86, Wdt = 160, Hgt = 4});
	map->Draw("Earth", {Algo = MAPALGO_Rect, X = 54, Y = 49, Wdt = 16, Hgt = 6});
	map->Draw("Earth", {Algo = MAPALGO_Rect, X = 105, Y = 38, Wdt = 18, Hgt = 17});
	map->Draw("Earth-earth_root", {Algo = MAPALGO_Rect, X = 0, Y = 55, Wdt = 160, Hgt = 2});
	return true;
}
