#pragma once

// New York toilet fix (new_york_toilet_fix, on by default): poisoned NPCs can use the toilet by the second-floor
// waiting lounge except while the job applicant is in that bathroom (qol/core/ToiletSwitch.h).

#include <Glacier/ZScene.h>

// Game thread, from the SetLoadingStage detour. At eLoading_ScenePlaying of a Freelancer mission in New York, sets the
// switch's type for the setting; the engine works the switch out again at once, and whenever the applicant comes or
// goes. Logs one "New York toilet:" line under log_ai_difficulty.
void FixToiletSwitch(ESceneLoadingStage p_Stage, ZEntitySceneContext* p_Context, bool p_On) noexcept;
