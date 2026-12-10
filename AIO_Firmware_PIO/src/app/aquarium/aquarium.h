#ifndef APP_AQUARIUM_H
#define APP_AQUARIUM_H

#include "sys/interface.h"

namespace fs
{
class FS;
}

extern APP_OBJ aquarium_app;
extern APP_OBJ realistic_aquarium_app;

// True for the Realistic page, including its pixel fallback.
bool aquariumRealisticActive();
// Takes the LVGL mutex while replacing the Realistic page's texture cache.
bool loadAquariumTheme(fs::FS &storage, const char *directory = nullptr);

#endif
