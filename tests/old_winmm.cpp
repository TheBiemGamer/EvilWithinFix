// Stands in for an older winmm.dll in the game folder. The asi recognises the one from EvilWithinFix 1.3.x
// by its log header; the one from 1.2.2 was Ultimate ASI Loader and must not stop the fix.
#ifdef LOADER
extern "C" __declspec(dllexport) const char kName[] = "Ultimate ASI Loader";
#else
extern "C" __declspec(dllexport) const char kLogHeader[] = "EvilWithinFix v1.3.1 - https://github.com/TheBiemGamer/EvilWithinFix";
#endif
