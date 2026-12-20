#pragma once
#include <property.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Live hardware values ("stats" property category). */
void rpc_stats_get(PropertyValueCallback out, char sep, void* context);

/** Stored look ("theme" property category). */
void rpc_theme_get(PropertyValueCallback out, char sep, void* context);

#ifdef __cplusplus
}
#endif
