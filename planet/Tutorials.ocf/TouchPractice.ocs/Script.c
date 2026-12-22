static guide;

protected func InitializePlayer(int plr)
{
	var clonk = GetCrew(plr, 0);
	if (!clonk)
		return;
	clonk->SetPosition(120, 204);
	clonk->SetCategory(clonk->GetCategory() | C4D_MouseSelect);
	clonk->CreateContents(Shovel);
	SetPlayerZoomByViewRange(plr, 560, 320, PLRZOOM_Direct);
	guide = CreateObject(TutorialGuide, 0, 0, plr);
	guide.practice_index = 0;
	guide->AddGuideMessage("$MsgTouchWelcome$");
	guide->AddGuideMessage("$MsgTouchMove$");
	guide->AddGuideMessage("$MsgTouchJump$");
	guide->AddGuideMessage("$MsgTouchDig$");
	guide->AddGuideMessage("$MsgTouchDrag$");
	guide->AddGuideMessage("$MsgTouchCamera$");
	guide->AddGuideMessage("$MsgTouchDone$");
	guide->ShowGuideMessage(0);
	return;
}
