// ============================================================================
//  web_files.h  -  the web page files on the SD card, and the file manager
//
//  Serves the pages (index.html, scripts, styles, images), lists, uploads and
//  deletes files. (Colour themes were removed 2026-12-11: the pages have light and dark.)
//
//  File names are checked (storage::isSafeFileName) before anything is read,
//  written or deleted, so a request can never reach outside the top folder.
// ============================================================================
#pragma once

#include <WebServer.h>

namespace web_files {

// "/", and the file manager (/api/files, /upload).
void registerRoutes(WebServer& server);

// Serves the file named in the address. Used as the "not found" handler, so any
// other address that names a file on the card is served.
void serveRequestedFile(WebServer& server);

// Uploads are refused while this returns true (the brew switch is on). On the
// ESP32 the main loop stops while a file arrives, so an upload during a shot
// would leave the pump unwatched. The connection is dropped at once instead.
// Not set = uploads always allowed.
void setUploadBlocker(bool (*isBusy)());

// Called when an upload that is allowed starts. The main loop stops while the file
// arrives, so the .ino switches the heater off here, as a Wi-Fi update does (audit
// 2026-12-16, MN-04). The heater control takes over again on the next loop pass.
void setUploadStarting(void (*hook)());

// Text for the Content-Type header.
const char* contentTypeFor(const String& path);

}  // namespace web_files
