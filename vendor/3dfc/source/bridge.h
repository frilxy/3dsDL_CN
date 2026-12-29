// SPDX-License-Identifier: MIT
#pragma once
#include "fontcache_3ds.h"

// A successful bind takes ownership of the relocated linear allocation.
// Otherwise the loader releases it and includes the failure in the log.
typedef FontCacheStatus (*FcBind)(CFNT_s *font, void *context);
void fc_bind_linear(const FontCacheOptions *options, FontCacheReport *report,
                    FcBind bind, void *context);
