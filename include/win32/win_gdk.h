#pragma once
// The Store port's GDK layer: startup, the signed-in user and the save folder. Original names and source path unknown.

// XGameSaveFilesGetFolderWithUiAsync's completion (141EEBB50) writes the save folder here (UTF-8, as the GDK returns
// it) and sets the flag; the filesystem's startup (1423862B0) stops with "GDK save directory not initialized!" when
// the flag is still clear.
extern char gdk_saveFolder[260];        // 1548F7560
extern bool gdk_saveFolderReady;        // 1548F11DA
