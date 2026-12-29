#pragma once

// The "Where it works" boxes of Backup Investigations and Loud Footsteps (Places.h), read from the ini and from the
// Settings tab.

#include "Places.h"

class FreelancerMod;

// Game thread: where_campaign, where_escalations and where_freelancer from the ini (a missing key gets its default
// written), logged.
fr::PlaceChoices LoadPlaces(FreelancerMod& p_Mod);
// Render thread: the same boxes as the Settings tab shows them now, before the mod reads them again.
fr::PlaceChoices MenuPlaces(FreelancerMod& p_Mod);
