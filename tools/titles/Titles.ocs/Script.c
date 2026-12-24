/**
	Title pictures
	Stage for the title pictures of the scenario folders and tutorials.
	tools/titles/render_titles.py fills it and takes the pictures.
*/

func Initialize()
{
	SetFoW(false, NO_OWNER);
	return true;
}

// The game needs a player, but nobody should see their Clonk.
func InitializePlayer(int player)
{
	var clonk = GetCrew(player);
	clonk->SetPosition(10, 10);
	clonk->SetAction("Idle");
	clonk.Visibility = VIS_None;
	clonk->SetName("");
	return true;
}

// Removes everything of the last picture.
global func ClearStage()
{
	for (var prop in FindObjects(Find_ID(TitleProp)))
		prop->RemoveObject();
	ClearParticles();
	return true;
}

// Puts the graphics of a definition on the stage, without its behaviour. x and y name the origin of
// the mesh, which is usually at the bottom. Size is in per mille; tilt leans the prop to the viewer.
global func PutProp(id def, string graphics, int x, int y, int size, int turn, int color, int tilt, int roll)
{
	var prop = CreateObject(TitleProp, x, y, NO_OWNER);
	prop->SetPosition(x, y);
	prop->SetGraphics(graphics, def);
	prop->SetColor(color ?? RGB(255, 255, 255));
	prop.MeshTransformation = Trans_Mul(Trans_Scale(size), Trans_Rotate(roll, 0, 0, 1), Trans_Rotate(tilt, 1, 0, 0), Trans_Rotate(turn, 0, 1, 0));
	if (def == Clonk)
		prop->Pose("Stand", 0, 5);
	return prop;
}

// Holds a figure in one moment of an animation.
global func Pose(string animation, int position, int slot)
{
	return this->PlayAnimation(animation, slot, Anim_Const(position), Anim_Const(1000));
}

// Gives a figure an object, attached to one of the bones for hands and back.
global func Hold(id def, string bone, array transformation)
{
	var prop = CreateObject(TitleProp, 0, 0, NO_OWNER);
	prop->SetGraphics(nil, def);
	prop->SetColor(GetColor());
	prop.Visibility = VIS_None;
	// Without this, the sword trails the light of a blow behind it.
	if (def == Sword)
		prop->Pose("Base", 0, 5);
	return AttachMesh(prop, bone, "main", transformation);
}

// Fire that shoots out of a rocket, from x and y in the direction of angle.
global func PutFire(int x, int y, int angle, int length, int width)
{
	for (var i = 0; i < 90; i++)
	{
		var way = Random(Random(length) + 1);
		var side = RandomX(-width, width) * (length - way / 2) / length / 2;
		var fade = 230 - 210 * way / length;
		var fire =
		{
			Size = width * (130 - 60 * way / length) / 100,
			Phase = Random(4),
			Rotation = Random(360),
			R = 255,
			G = fade,
			B = fade * fade / 800,
			Alpha = 75,
			BlitMode = GFX_BLIT_Additive
		};
		CreateParticle("FireDense", x + Sin(angle, way) + Cos(angle, side), y - Cos(angle, way) + Sin(angle, side), 0, 0, 0, fire, 1);
	}
	return true;
}

// The picture is taken in front of black and of white; the difference is the transparency.
global func SetBackdrop(int color)
{
	SetSkyAdjust(RGBa(255, 255, 255, 0), color);
	return true;
}
