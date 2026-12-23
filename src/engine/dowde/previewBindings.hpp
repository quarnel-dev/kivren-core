// SPDX-License-Identifier: MPL-2.0

#pragma once

#include <windows.h>

namespace kivren::preview {

bool StopPreviewBindings();

using Unary = void (*)(void*);
using ActivateFn = void (*)(void*, const char*, int);
using PtrFn = void* (*)(void*);
using TextFn = const char* (*)(const void*);

using BindRaw = void (*)(void*, void*);
using BindChild = void (*)(void*, const void*, const char*);
using TextureFn = bool (*)(void*, const char*, unsigned long long);
using SetVisibleFn = void (*)(void*, bool);

using ApplyFn = void (*)(void*, void*);
using PaintFn = void (*)(void*, unsigned, void*, void*, void*, void*);

extern ActivateFn activateStock;
extern Unary drawStock, constructLabel, destroyLabel, unbind;
extern PtrFn currentScreen, getRoot, getWidget;
extern TextFn screenName, widgetName;
extern BindRaw bindRaw;
extern BindChild bindChild;
extern TextureFn setTexture;
extern SetVisibleFn setVisible;
extern Unary constructProxy, destroyProxy;

extern ApplyFn originalApply;
extern PaintFn stockPaint;
extern DWORD owner;

bool IsPainter(const char* name);
void Log(const char* line);

} // namespace kivren::preview
