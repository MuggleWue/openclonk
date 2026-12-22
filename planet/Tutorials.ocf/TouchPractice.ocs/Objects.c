func InitializeObjects()
{
	var chest = CreateObjectAbove(Chest, 340, 218);
	var shovel = CreateObjectAbove(Shovel, 260, 218);
	chest->SetCategory(chest->GetCategory() | C4D_MouseSelect);
	shovel->SetCategory(shovel->GetCategory() | C4D_MouseSelect);
	CreateObjectAbove(Tree_Coconut, 34, 218);
	CreateObjectAbove(Tree_Coconut, 145, 218);
	return true;
}
