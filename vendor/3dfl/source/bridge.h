// SPDX-License-Identifier: MIT
#pragma once
#include "fontloader_3ds.h"

// A successful bind takes ownership of the relocated linear allocation.
// Otherwise the loader releases it and reports the error in memory.
typedef FontLoaderStatus (*FlBind)(CFNT_s *font, void *context);
void fl_bind_linear(const FontLoaderOptions *options, FontLoaderReport *report,
                    FlBind bind, void *context);
