#include "web_files.h"

#include <Arduino.h>
#include <stdio.h>
#include <string.h>

#include "config.h"
#include "own_network.h"
#include "storage.h"
#include "web_reply.h"

namespace web_files {

namespace {

bool endsWith(const String& s, const char* suffix) {
  const size_t n = strlen(suffix);
  return s.length() >= n && strcmp(s.c_str() + s.length() - n, suffix) == 0;
}

// "/app.css" or "app.css" -> "app.css"
String nameFromPath(const String& path) {
  return (path.length() > 0 && path[0] == '/') ? String(path.c_str() + 1) : path;
}

// A name that may not be served or deleted: not a safe file name, or the settings file
// asked for from the machine's own network (S3).
bool refusedName(WebServer& server, const String& name) {
  return !storage::isSafeFileName(name.c_str()) ||
         (isSettingsFileName(name.c_str()) && requestFromOwnNetwork(server));
}

// ---- serving ----
void streamFileOrError(WebServer& server, const String& path) {
  const String name = nameFromPath(path);
  if (refusedName(server, name)) {
    server.send(404, "text/plain", "File Not Found");
    return;
  }
  File file = storage::openRead(path.c_str());
  if (!file || file.isDirectory()) {
    server.send(404, "text/plain", "File Not Found");
    return;
  }
  server.streamFile(file, contentTypeFor(path));
  file.close();
}

void handleIndex(WebServer& server) {
  File file = storage::openRead(config::kIndexPath);
  if (!file) {
    // the page is on the card, so without it this is all a phone can be told (Skorch, 2026-12-23)
    const char* what = storage::isMounted()
        ? "<h2>The web page is missing</h2><p>The SD card works, but index.html is not on it. Copy the Discreet files to the card.</p>"
        : "<h2>No SD card (E5)</h2><p>The machine can't read its SD card, and this page is kept on it. Switch the machine off, push the card in, "
          "and switch it on again. The card must be FAT32, with the Discreet files on it.</p>";
    server.send(500, "text/html", String("<!DOCTYPE html><meta charset=utf-8><meta name=viewport content='width=device-width'><title>Discreet Coffee</title>"
                                         "<body style='font-family:sans-serif;padding:24px'>") + what);
    return;
  }
  server.streamFile(file, "text/html");
  file.close();
}

// ---- listing ----
void appendJsonText(String& out, const char* text) {
  out += '"';
  for (const char* p = text; *p; p++) {
    const char c = *p;
    if (c == '"' || c == '\\') { out += '\\'; out += c; }
    else if (static_cast<unsigned char>(c) < 0x20) { out += ' '; }
    else out += c;
  }
  out += '"';
}

bool s_listHidesSettings = false;   // this listing is for the own network (S3): leave config.* out

void collectEntry(const char* name, size_t sizeBytes, void* context) {
  if (s_listHidesSettings && isSettingsFileName(name[0] == '/' ? name + 1 : name)) return;
  String& json = *static_cast<String*>(context);
  if (json.length() > 1) json += ",";
  json += "{\"name\":";
  appendJsonText(json, name);
  char size[24];
  snprintf(size, sizeof(size), "%lu", static_cast<unsigned long>(sizeBytes));
  json += ",\"size\":";
  json += size;
  json += "}";
}

void handleList(WebServer& server) {
  if (!storage::isMounted()) {
    server.send(500, "application/json", "[]");
    return;
  }
  String json = "[";
  s_listHidesSettings = requestFromOwnNetwork(server);
  storage::forEachFile(collectEntry, &json);
  json += "]";
  server.send(200, "application/json", json);
}

// ---- deleting ----
void handleDelete(WebServer& server) {
  if (web_reply::fromAnotherSite(server)) return;
  if (!server.hasArg("name")) {
    server.send(400, "text/plain", "Missing 'name' argument");
    return;
  }
  const String name = nameFromPath(server.arg("name"));
  if (refusedName(server, name)) {
    server.send(400, "text/plain", "Invalid file name");
    return;
  }
  const String path = "/" + name;
  if (!storage::exists(path.c_str())) {
    server.send(404, "text/plain", "File Not Found");
    return;
  }
  if (storage::remove(path.c_str())) server.send(200, "text/plain", "File deleted successfully");
  else server.send(500, "text/plain", "Failed to delete file");
}

// ---- uploading ----
// A file arrives under a temporary name and takes its own name only once all of it is on the card (V2.4.1,
// audit MN-06). So a full card or a lost connection leaves the old file as it was, not half a page.
constexpr const char* kUploadTempPath = "/upload.tmp";
File        s_uploadFile;
String      s_uploadPath;                 // where it goes once it is complete
const char* s_uploadError = nullptr;      // why it failed, for the page (nullptr = all well)
bool (*s_uploadBlocker)() = nullptr;
void (*s_uploadStarting)() = nullptr;

// Gives up on the file arriving now: the temporary copy goes, the old file stays.
void dropUpload(const char* why) {
  if (s_uploadFile) s_uploadFile.close();
  s_uploadFile = File();
  storage::remove(kUploadTempPath);
  s_uploadError = why;
  Serial.printf("Upload failed: %s\n", why);
}

// True if the temporary copy on the card is as long as what was sent. A full card can take the writes
// into its buffer and only lose them when the file is closed, so counting the writes is not enough.
bool wholeFileArrived(size_t sentBytes) {
  File f = storage::openRead(kUploadTempPath);
  const bool whole = f && f.size() == sentBytes;
  if (f) f.close();
  return whole;
}

void handleUploadData(WebServer& server) {
  constexpr const char* kCardFull = "The SD card is full or can't be written";
  HTTPUpload& upload = server.upload();
  if (upload.status == UPLOAD_FILE_START) {
    s_uploadError = nullptr;
    s_uploadFile = File();
    if (s_uploadBlocker && s_uploadBlocker()) {
      Serial.println("Upload refused: a shot is running");
      server.client().stop();   // the server then gives up on the upload straight away
      return;
    }
    if (web_reply::isFromAnotherSite(server)) {
      Serial.println("Upload refused: sent by another website");
      server.client().stop();
      return;
    }
    if (s_uploadStarting) s_uploadStarting();   // the loop stops while the file arrives: heater off (MN-04)
    const String name = upload.filename;
    if (!storage::isSafeFileName(name.c_str())) {
      Serial.println("Upload refused: unsafe file name");
      s_uploadError = "That file name can't be used";
      return;
    }
    s_uploadPath = "/" + name;
    s_uploadFile = storage::openWrite(kUploadTempPath);
    if (!s_uploadFile) dropUpload("The SD card can't be written. Is it in?");
  } else if (upload.status == UPLOAD_FILE_WRITE) {
    if (s_uploadFile && s_uploadFile.write(upload.buf, upload.currentSize) != upload.currentSize) dropUpload(kCardFull);
  } else if (upload.status == UPLOAD_FILE_END) {
    if (!s_uploadFile) return;                  // it has failed already
    s_uploadFile.close();
    s_uploadFile = File();
    if (!wholeFileArrived(upload.totalSize)) dropUpload(kCardFull);
    else if (!storage::rename(kUploadTempPath, s_uploadPath.c_str())) dropUpload("The new file could not be put in place");
    else Serial.println("Upload finished");
  } else if (s_uploadFile) {                    // the connection was lost part way
    dropUpload("The connection was lost");
  }
}

void handleUploadDone(WebServer& server) {
  if (s_uploadError != nullptr) {
    server.send(500, "text/plain", s_uploadError);
    return;
  }
  server.sendHeader("Location", "/upload.html?success=1");
  server.send(303);
}

}  // namespace

const char* contentTypeFor(const String& filename) {
  if (endsWith(filename, ".html")) return "text/html";
  if (endsWith(filename, ".css"))  return "text/css";
  if (endsWith(filename, ".js"))   return "application/javascript";
  if (endsWith(filename, ".png"))  return "image/png";
  if (endsWith(filename, ".jpg"))  return "image/jpeg";
  if (endsWith(filename, ".ico"))  return "image/x-icon";
  if (endsWith(filename, ".json")) return "application/json";
  return "text/plain";
}

void setUploadBlocker(bool (*isBusy)()) { s_uploadBlocker = isBusy; }
void setUploadStarting(void (*hook)()) { s_uploadStarting = hook; }

void serveRequestedFile(WebServer& server) {
  String path = server.uri();
  if (endsWith(path, "/")) path += "index.html";
  streamFileOrError(server, path);
}

namespace {
WebServer* s_server = nullptr;   // the server the routes are on (set by registerRoutes)

// Each route is a plain function, not a lambda, so all of them share one std::function
// wrapper in the web server (less flash). route<h> calls a handler with the server.
template <void (*Handler)(WebServer&)>
void route() { Handler(*s_server); }
}  // namespace

void registerRoutes(WebServer& server) {
  s_server = &server;
  server.on("/", HTTP_GET, route<handleIndex>);

  // upload: the data handler runs while the file arrives, then the first handler redirects
  server.on("/upload", HTTP_POST, route<handleUploadDone>, route<handleUploadData>);
  server.on("/api/files/upload", HTTP_POST, route<handleUploadDone>, route<handleUploadData>);

  server.on("/api/files", HTTP_GET, route<handleList>);
  server.on("/api/files", HTTP_DELETE, route<handleDelete>);

}

}  // namespace web_files
