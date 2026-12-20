#pragma once
#include <property.h>

typedef void (*PropertyValueCallbackGetter)(PropertyValueCallback out, char sep, void* context);

#ifdef __cplusplus
extern "C" {
#endif

/** Live hardware values ("stats" property category). */
void rpc_stats_get(PropertyValueCallback out, char sep, void* context);

/** Stored look ("theme" property category). */
/* "embo.*" property keys used as commands by Embo Zero Studio. Returns the
 * reply value ("ok" or a short result word). */
const char* rpc_embo_command(const char* cmd);

/* Embo the pet (desktop service) registers its "embopet" property category
 * and its commands embo.pet.* / embo.env.* here. */
typedef const char* (*RpcEmboPetCommand)(const char* cmd);
void rpc_embo_pet_register(PropertyValueCallbackGetter get, RpcEmboPetCommand command);
/* "embopet" category; false if no provider is registered. */
bool rpc_embo_pet_get(PropertyValueCallback out, char sep, void* context);
/* true while the Studio drives the LED gauge itself (embo.progress). */
bool rpc_embo_job_active(void);
void rpc_theme_get(PropertyValueCallback out, char sep, void* context);

#ifdef __cplusplus
}
#endif
