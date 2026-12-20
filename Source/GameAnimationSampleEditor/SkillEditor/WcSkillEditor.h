#pragma once

#include "Templates/SharedPointer.h"

class SWidget;
class UBlueprint;

namespace WcSkillEditor
{
	TSharedRef<SWidget> CreateContent(UBlueprint* Blueprint);
	void RegisterMenu();
	void CloseWindows();
}
