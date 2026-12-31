#pragma once
#include <windows.h>

extern bool reflections; // false while a picture without them is taken
extern int drawn;

void OnRelease(void (*work)(int)); // before Direct3D starts over
void UseLast(int sampler);
bool ReadBuffer(const char *name, int format, void *out, int *wide, int *high);
extern "C" __declspec(dllexport) bool Frame(BYTE *out, int *wide, int *high);
