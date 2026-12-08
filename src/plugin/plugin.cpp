#include <fbsdk/fbsdk.h>

FBLibraryDeclare(movin_live) {
    FBLibraryRegister(movin_device);
    FBLibraryRegister(movin_layout);
}
FBLibraryDeclareEnd;

bool FBLibrary::LibInit() { return true; }
bool FBLibrary::LibOpen() { return true; }
bool FBLibrary::LibReady() { return true; }
bool FBLibrary::LibClose() { return true; }
bool FBLibrary::LibRelease() { return true; }
