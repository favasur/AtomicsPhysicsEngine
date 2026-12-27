#include "seasons.h"

// The seasons helper is header-only right now: its formulas are short and pure, so tests and the game can both use them
// without a separate translation unit. This file keeps the library entry in the sandbox module for future growth.
namespace sandbox::seasons {
static_assert(OBLIQUITY_RAD > 0.410150 && OBLIQUITY_RAD < 0.410155, "axial tilt is about 23.5 degrees");
}
