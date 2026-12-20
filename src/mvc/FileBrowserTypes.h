/*-----------------------------------------------------------------------------
 * Copyright (c) 2012, UChicago Argonne, LLC
 * See LICENSE file.
 *---------------------------------------------------------------------------*/

#ifndef FILE_BROWSER_TYPES_H
#define FILE_BROWSER_TYPES_H

//---------------------------------------------------------------------------

// Shared by both workspace file browsers and by the models behind them, so
// neither browser has to include the other's headers for them.

enum File_Loaded_Status { UNLOADED, LOADED, FAILED_LOADING };

// Where a file sits in the browser. The first three mirror the file lists
// MapsWorkspaceModel scans for and are the three tabs the classic view shows;
// OTHER is everything else in the workspace directory and exists only in the
// tree view, which browses it straight off the filesystem.
enum class FILE_GROUP { ANALYZED, RAW, VLM, OTHER };

const int FILE_GROUP_COUNT = 4;

//---------------------------------------------------------------------------

#endif /* FileBrowserTypes_H_ */

//---------------------------------------------------------------------------
