#include Library_Map

// Only sky, so that everything but the props can be made transparent.
func InitializeMap(proplist map)
{
	map->Resize(40, 30);
	return true;
}
