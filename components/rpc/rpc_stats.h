#pragma once
#include <property.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Live hardware values ("stats" property category). */
void rpc_stats_get(PropertyValueCallback out, char sep, void* context);

/** Stored look ("theme" property category). */
/* "embo.*" property keys used as commands by Embo Zero Studio. */
void rpc_embo_command(const char* cmd);
/* true while the Studio drives the LED gauge itself (embo.progress). */
bool rpc_embo_job_active(void);
void rpc_theme_get(PropertyValueCallback out, char sep, void* context);

#ifdef __cplusplus
}
#endif
