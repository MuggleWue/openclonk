#appendto Chest

local MouseDrag = MD_DropTarget;

public func OnMouseDrop(int plr, object source)
{
	if (!source)
		return false;
	return Collect(source, true);
}
