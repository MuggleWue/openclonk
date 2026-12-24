/*
 * OpenClonk, http://www.openclonk.org
 *
 * Distributed under the terms of the ISC license; see accompanying file
 * "COPYING" for details.
 */
// Startup screen for free play: all options of the sandbox at a glance

#ifndef INC_C4StartupSandboxDlg
#define INC_C4StartupSandboxDlg

#include "gui/C4Startup.h"
#include "player/C4ScenarioParameters.h"

class C4StartupSandboxDlg : public C4StartupDlg
{
public:
	C4StartupSandboxDlg();

	static bool IsSandbox(const std::string &scenario_filename);
	static std::string FindSandbox(); // full path; empty if the scenario is missing

protected:
	bool OnEnter() override { DoStart(); return true; }
	bool OnEscape() override { DoBack(); return true; }

private:
	class OptionLabel;
	class ChoiceButton;

	C4ScenarioParameterDefs parameter_defs;
	std::string scenario_filename; // full path; empty if the scenario is missing
	static C4ScenarioParameters parameters; // kept for the next round until the program ends

	void LoadScenario();
	const C4ScenarioParameterDef::Option *GetChoice(const C4ScenarioParameterDef &def) const;
	void OnBackBtn(C4GUI::Control *) { DoBack(); }
	void OnStartBtn(C4GUI::Control *) { DoStart(); }
	void DoBack();
	void DoStart();
};

#endif // INC_C4StartupSandboxDlg
