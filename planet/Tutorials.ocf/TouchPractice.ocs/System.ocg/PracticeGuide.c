global func PlayerControl(int plr, int ctrl, id spec_id, int x, int y, int strength, bool repeat, int status)
{
	if (ctrl != CON_TouchGuideNext)
		return _inherited(plr, ctrl, spec_id, x, y, strength, repeat, status, ...);
	if (status != CONS_Down)
		return true;
	var guide = FindObject(Find_ID(TutorialGuide), Find_Owner(plr));
	if (!guide || guide->GetMessageCount() == 0)
		return true;
	var index = (guide.practice_index + 1) % guide->GetMessageCount();
	guide.practice_index = index;
	guide->ShowGuideMessage(index);
	return true;
}
