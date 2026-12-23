/**
	Touch Practice

	Teaches the gestures one by one. Every step ends by itself once the player
	has done what it asks for.
*/

static const PRACTICE_Move = 0;
static const PRACTICE_Jump = 1;
static const PRACTICE_Dig = 2;
static const PRACTICE_PickUp = 3;
static const PRACTICE_Throw = 4;
static const PRACTICE_Interact = 5;
static const PRACTICE_Contents = 6;
static const PRACTICE_Free = 7;

static guide;

protected func InitializePlayer(int plr)
{
	var clonk = GetCrew(plr, 0);
	if (!clonk)
		return;
	clonk->SetPosition(120, 204);
	clonk->CreateContents(Shovel);
	SetPlayerZoomByViewRange(plr, 560, 320, PLRZOOM_Direct);

	guide = CreateObject(TutorialGuide, 0, 0, plr);
	for (var message in ["$MsgTouchMove$", "$MsgTouchJump$", "$MsgTouchDig$", "$MsgTouchPickUp$", "$MsgTouchThrow$", "$MsgTouchInteract$", "$MsgTouchContents$", "$MsgTouchFree$"])
		guide->AddGuideMessage(message, message);
	guide->ShowGuideMessage(PRACTICE_Move);
	return;
}

// The player can also leaf through the steps. The one shown is the one to do.
protected func OnGuideMessageShown(int plr, int index)
{
	RemoveEffect("Practice");
	if (index >= PRACTICE_Free)
		return;
	var fx = AddEffect("Practice", nil, 1, 5);
	fx.plr = plr;
	fx.step = index;
	// Things to practise with
	if (index == PRACTICE_PickUp || index == PRACTICE_Throw)
		ProvideRocks(plr, index == PRACTICE_Throw);
	return;
}

private func ProvideRocks(int plr, bool in_hand)
{
	var clonk = GetCursor(plr);
	if (!clonk || FindObject(Find_ID(Rock), Find_Or(Find_Container(clonk), Find_And(Find_NoContainer(), Find_Distance(150, clonk->GetX(), clonk->GetY())))))
		return;
	if (in_hand)
		clonk->CreateContents(Rock);
	else
		for (var i = 0; i < 2; ++i)
			CreateObject(Rock, clonk->GetX() - 8 + 16 * i, clonk->GetY());
	return;
}

global func FxPracticeTimer(object target, proplist fx, int time)
{
	var clonk = GetCursor(fx.plr);
	if (!clonk)
		return FX_OK;
	if (!fx.started)
	{
		fx.started = true;
		fx.x = clonk->GetX();
		fx.rocks = clonk->ContentsCount(Rock);
		fx.thrown = 0;
	}
	if (fx.done_time)
	{
		// Let the player see the result before the next step is shown.
		if (time >= fx.done_time + 40 && guide)
			guide->ShowGuideMessage(fx.step + 1);
		return FX_OK;
	}
	if (!IsPracticeStepDone(fx, clonk))
		return FX_OK;
	fx.done_time = time;
	Sound("UI::Confirmed", true, nil, fx.plr);
	return FX_OK;
}

global func IsPracticeStepDone(proplist fx, object clonk)
{
	var action = clonk->GetAction();
	if (fx.step == PRACTICE_Move)
		return Abs(clonk->GetX() - fx.x) > 60;
	if (fx.step == PRACTICE_Jump)
		return action == "Jump";
	if (fx.step == PRACTICE_Dig)
	{
		if (action == "Dig") ++fx.dug;
		return fx.dug >= 6;
	}
	var rocks = clonk->ContentsCount(Rock);
	if (fx.step == PRACTICE_PickUp)
	{
		if (rocks > fx.rocks) return true;
		fx.rocks = rocks;
		return false;
	}
	if (fx.step == PRACTICE_Throw)
	{
		var flying = FindObject(Find_ID(Rock), Find_NoContainer(), Find_Distance(150, clonk->GetX(), clonk->GetY()));
		return rocks < fx.rocks && flying;
	}
	if (fx.step == PRACTICE_Interact)
		return clonk->GetProcedure() == "PUSH";
	if (fx.step == PRACTICE_Contents)
		return !!clonk->~GetMenu();
	return false;
}
