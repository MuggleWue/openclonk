/**
	Gestures
	Stage for the animated scenes of the touch gestures in the help.
	tools/help/record_gestures.py prepares the scenes, touches the screen and records them.
*/

static const SCENE_Width = 280;
static const SCENE_Ground = 104;

static g_clonk;

func InitializePlayer(int player)
{
	g_clonk = GetCrew(player);
	g_clonk->SetName("");
	g_clonk->SetColor(RGB(40, 90, 220));
	SetPlayerZoomByViewRange(player, 100, 100, PLRZOOM_LimitMin);
	return;
}

// Puts the Clonk into the scene with this number.
global func Scene(int number, int x, int dir)
{
	g_scene_x = number * SCENE_Width;
	while (g_clonk->Contents())
		g_clonk->Contents()->RemoveObject();
	g_clonk->SetAction("Walk");
	g_clonk->SetComDir(COMD_Stop);
	g_clonk->SetSpeed();
	g_clonk->SetPosition(g_scene_x + x, SCENE_Ground - 10);
	g_clonk->SetDir(dir);
	return true;
}

static g_scene_x;

global func Put(id def, int x, int y)
{
	return CreateObjectAbove(def, g_scene_x + x, SCENE_Ground - y, g_clonk->GetOwner());
}

// Trees and grass behind the scene, which do not move
global func Backdrop(array trees)
{
	for (var tree in trees)
	{
		var plant = Put(tree[0], tree[1], (tree[2] ?? 0) - 2);
		plant.Plane = 50;
	}
	for (var x = 6; x < SCENE_Width; x += 9 + Random(14))
	{
		var y = 0;
		while (!GBackSolid(g_scene_x + x, y)) ++y;
		var grass = CreateObjectAbove(Grass, g_scene_x + x, y + 2, NO_OWNER);
		if (grass) grass.Plane = 60;
	}
	return true;
}

// Nothing of the display during the game belongs into the scenes.
global func GuiOpen()
{
	return;
}
