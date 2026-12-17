#pragma once

#include <storage/storage.h>

#define NAMECHANGER_HEADER  "Flipper Name File"
#define NAMECHANGER_VERSION 1
#define NAMECHANGER_PATH    EXT_PATH("embo/name.settings")

/* Embo SD layout: everything that used to live in /ext/dolphin (idle
 * animations, manifest, name.settings) is in /ext/embo since 2.0.0-dh18. */
#define EMBO_SD_DIR        EXT_PATH("embo")
#define EMBO_SD_LEGACY_DIR EXT_PATH("dolphin")

/** Move an old /ext/dolphin folder to /ext/embo (once; cheap when there is
 *  nothing to do). Stock Flipper dolphin animations are dropped, everything
 *  else is kept. Safe to call from any thread that may use storage. */
void embo_sd_migrate(Storage* storage);
