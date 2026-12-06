#pragma once

#include "ModelerWin32.h"

namespace prince {

class ProfileEditor;

void EditProfilePoints(HWND owner, ProfileEditor& editor);
bool EditShapeOptions(HWND owner, ProfileEditor& editor);

}
