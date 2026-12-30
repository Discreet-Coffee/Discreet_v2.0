// The web page's files on the SD card, and the file manager. File names are checked first, so a request can't leave the top folder.
#pragma once

#include <WebServer.h>

namespace web_files {

// "/", and the file manager (/api/files, /upload).
void registerRoutes(WebServer& server);

// Serves the file named in the address. Used as the "not found" handler, so any
// other address that names a file on the card is served.
void serveRequestedFile(WebServer& server);

// Uploads are refused while this returns true (the brew switch is on): the main loop stops while a file arrives.
void setUploadBlocker(bool (*isBusy)());

// Called when an upload that is allowed starts. The main loop stops while the file
// arrives, so the .ino switches the heater off here, as a Wi-Fi update does.
// The heater control takes over again on the next loop pass.
void setUploadStarting(void (*hook)());

// Text for the Content-Type header.
const char* contentTypeFor(const String& path);

}  // namespace web_files
