// SPDX-License-Identifier: MPL-2.0

#pragma once

namespace kivren::preview {

void Activate(void* mgr, const char* name, int kind);
void Draw(void* mgr);
bool ResetFrontendPreview();

void QueueApply(void* preview, void* scheme);
void SplitPaint(void* reserved, unsigned options, void* model, void* palette, void* badge,
                void* banner);

} // namespace kivren::preview
