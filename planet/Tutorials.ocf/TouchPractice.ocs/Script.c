/**
	Touch Practice

	Teaches the gestures one by one. Every step ends by itself once the player
	has done what it asks for. The last one is the goal of the round: dig gold
	out of the hill and throw it into the lorry.
*/

static const PRACTICE_Move = 0;
static const PRACTICE_Jump = 1;
static const PRACTICE_Dig = 2;
static const PRACTICE_PickUp = 3;
static const PRACTICE_Throw = 4;
static const PRACTICE_Target = 5;
static const PRACTICE_Interact = 6;
static const PRACTICE_Contents = 7;
static const PRACTICE_View = 8;
static const PRACTICE_Gold = 9;

static const PRACTICE_GoldCount = 3;

static guide;

protected func Initialize()
{
	var goal = CreateObject(Goal_Tutorial);
	goal.Name = "$MsgGoalName$";
	goal.Description = "$MsgGoalDescription$";
	ProvideGold();
	SetNextScenario("Tutorials.ocf\\TouchPractice.ocs", "$MsgRepeatRound$", "$MsgRepeatRoundDesc$");
	return;
}

// Gamecall from goals, set next mission.
protected func OnGoalsFulfilled()
{
	// Achievement: Tutorial completed.
	GainScenarioAchievement("TutorialCompleted", 3);
	SetNextScenario("Tutorials.ocf\\Tutorial01.ocs", "$MsgNextTutorial$", "$MsgNextTutorialDesc$");
	// Normal scenario ending by goal library.
	return false;
}

protected func InitializePlayer(int plr)
{
	var clonk = GetCrew(plr, 0);
	if (!clonk)
		return;
	clonk->SetPosition(120, 204);
	clonk->CreateContents(Shovel);
	SetPlayerZoomByViewRange(plr, 560, 320, PLRZOOM_Direct);

	guide = CreateObject(TutorialGuide, 0, 0, plr);
	for (var message in ["$MsgTouchMove$", "$MsgTouchJump$", "$MsgTouchDig$", "$MsgTouchPickUp$", "$MsgTouchThrow$", "$MsgTouchTarget$", "$MsgTouchInteract$", "$MsgTouchContents$", "$MsgTouchView$", "$MsgTouchGold$"])
		guide->AddGuideMessage(message, message);
	guide->ShowGuideMessage(PRACTICE_Move);
	return;
}

// The player can also leaf through the steps. The one shown is the one to do.
protected func OnGuideMessageShown(int plr, int index)
{
	RemoveEffect("Practice");
	// Only the message for winning comes after the gold.
	if (index > PRACTICE_Gold)
		return;
	var fx = AddEffect("Practice", nil, 1, 2);
	fx.plr = plr;
	fx.step = index;
	// Things to practise with
	if (index == PRACTICE_PickUp || index == PRACTICE_Throw || index == PRACTICE_Target)
		ProvideRocks(plr, index != PRACTICE_PickUp);
	if (index == PRACTICE_Target || index == PRACTICE_Interact)
		TutArrowShowTarget(ProvideLorry());
	return;
}

protected func OnGuideMessageRemoved(int plr, int index)
{
	TutArrowClear();
	return;
}

// The round can always be won, even if something got lost.
global func ProvideLorry()
{
	return FindObject(Find_ID(Lorry)) ?? CreateObjectAbove(Lorry, 350, 218);
}

global func ProvideGold()
{
	for (var i = ObjectCount(Find_ID(Nugget)); i < PRACTICE_GoldCount; ++i)
		CreateObject(Nugget, 444 + 15 * i, 207 - 3 * (i % 2));
	return;
}

global func ProvideRocks(int plr, bool in_hand)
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
	}
	if (fx.done_time)
	{
		// Let the player see the result before the next step is shown.
		if (time < fx.done_time + 40 || !guide)
			return FX_OK;
		if (fx.step == PRACTICE_Gold)
		{
			var goal = FindObject(Find_ID(Goal_Tutorial));
			if (!goal || goal->IsFulfilled())
				return FX_Execute_Kill;
			guide->AddGuideMessage("$MsgTutorialCompleted$");
			goal->Fulfill();
		}
		guide->ShowGuideMessage(fx.step + 1);
		return FX_OK;
	}
	if (!IsPracticeStepDone(fx, clonk, time))
		return FX_OK;
	fx.done_time = time;
	Sound("UI::Confirmed", true, nil, fx.plr);
	return FX_OK;
}

global func IsPracticeStepDone(proplist fx, object clonk, int time)
{
	var action = clonk->GetAction();
	if (fx.step == PRACTICE_Move)
		return Abs(clonk->GetX() - fx.x) > 60;
	if (fx.step == PRACTICE_Jump)
		return action == "Jump";
	if (fx.step == PRACTICE_Dig)
	{
		if (action == "Dig") ++fx.dug;
		return fx.dug >= 15;
	}
	var rocks = clonk->ContentsCount(Rock);
	if (fx.step == PRACTICE_PickUp)
	{
		if (rocks > fx.rocks) return true;
		fx.rocks = rocks;
		return false;
	}
	if (fx.step == PRACTICE_Throw || fx.step == PRACTICE_Target)
	{
		// A new rock if the last one is out of reach
		if (!(time % 70))
			ProvideRocks(fx.plr);
	}
	if (fx.step == PRACTICE_Throw)
	{
		// Dropping does not count. The Clonk has this effect for a moment after a throw.
		var throw = GetEffect("BlockBlowControl", clonk);
		return throw && throw.obj && throw.obj->GetID() == Rock;
	}
	if (fx.step == PRACTICE_Target)
	{
		var hits = ProvideLorry()->ContentsCount(Rock);
		if (fx.hits != nil && hits > fx.hits) return true;
		fx.hits = hits;
		return false;
	}
	if (fx.step == PRACTICE_Interact)
		return clonk->GetProcedure() == "PUSH";
	if (fx.step == PRACTICE_Contents)
		return !!clonk->~GetMenu();
	// Nothing to do here, only time to read and to try it. An open menu covers the message.
	if (fx.step == PRACTICE_View)
	{
		if (!clonk->~GetMenu()) ++fx.read;
		return fx.read >= 215;
	}
	if (fx.step == PRACTICE_Gold)
		return IsGoldLoaded(fx, clonk, time);
	return false;
}

global func IsGoldLoaded(proplist fx, object clonk, int time)
{
	var lorry = ProvideLorry();
	if (!(time % 70))
		ProvideGold();
	var loaded = lorry->ContentsCount(Nugget);
	if (loaded != fx.loaded && (loaded || fx.loaded))
		lorry->Message("$MsgGoldLoaded$", loaded, PRACTICE_GoldCount);
	fx.loaded = loaded;
	if (loaded >= PRACTICE_GoldCount)
	{
		TutArrowClear();
		return true;
	}
	// Show where to go: to the next nugget, or to the lorry with it
	var target = lorry;
	if (!clonk->ContentsCount(Nugget))
		target = clonk->FindObject(Find_ID(Nugget), Find_NoContainer(), clonk->Sort_Distance()) ?? lorry;
	if (target != fx.target)
	{
		TutArrowClear();
		TutArrowShowTarget(target);
		fx.target = target;
	}
	return false;
}
