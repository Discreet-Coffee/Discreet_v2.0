#include "web_files.h"

#include <Arduino.h>
#include <stdio.h>
#include <string.h>

#include "config.h"
#include "storage.h"

namespace web_files {

namespace {

constexpr size_t kCopyChunkBytes = 256;

bool endsWith(const String& s, const char* suffix) {
  const size_t n = strlen(suffix);
  return s.length() >= n && strcmp(s.c_str() + s.length() - n, suffix) == 0;
}

// "/theme.css" or "theme.css" -> "theme.css"
String nameFromPath(const String& path) {
  return (path.length() > 0 && path[0] == '/') ? String(path.c_str() + 1) : path;
}

// ---- serving ----
void streamFileOrError(WebServer& server, const String& path) {
  const String name = nameFromPath(path);
  if (!storage::isSafeFileName(name.c_str())) {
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
    server.send(500, "text/plain", "File not found");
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

void collectEntry(const char* name, size_t sizeBytes, void* context) {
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
  storage::forEachFile(collectEntry, &json);
  json += "]";
  server.send(200, "application/json", json);
}

// ---- deleting ----
void handleDelete(WebServer& server) {
  if (!server.hasArg("name")) {
    server.send(400, "text/plain", "Missing 'name' argument");
    return;
  }
  const String name = nameFromPath(server.arg("name"));
  if (!storage::isSafeFileName(name.c_str())) {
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
File s_uploadFile;
bool (*s_uploadBlocker)() = nullptr;

void handleUploadData(WebServer& server) {
  HTTPUpload& upload = server.upload();
  if (upload.status == UPLOAD_FILE_START) {
    if (s_uploadBlocker && s_uploadBlocker()) {
      Serial.println("Upload refused: a shot is running");
      s_uploadFile = File();
      server.client().stop();   // the server then gives up on the upload straight away
      return;
    }
    const String name = upload.filename;
    if (!storage::isSafeFileName(name.c_str())) {
      Serial.println("Upload refused: unsafe file name");
      s_uploadFile = File();
      return;
    }
    s_uploadFile = storage::openWrite(("/" + name).c_str());
    if (!s_uploadFile) Serial.println("Failed to open file for writing");
  } else if (upload.status == UPLOAD_FILE_WRITE) {
    if (s_uploadFile) s_uploadFile.write(upload.buf, upload.currentSize);
  } else if (upload.status == UPLOAD_FILE_END) {
    if (s_uploadFile) {
      s_uploadFile.close();
      Serial.println("Upload finished");
    }
  }
}

void handleUploadDone(WebServer& server) {
  server.sendHeader("Location", "/upload.html?success=1");
  server.send(303);
}

// ---- themes ----
bool copyFile(const char* fromPath, const char* toPath) {
  File source = storage::openRead(fromPath);
  if (!source) return false;
  File target = storage::openWrite(toPath);
  if (!target) {
    source.close();
    return false;
  }
  uint8_t chunk[kCopyChunkBytes];
  bool ok = true;
  while (source.available()) {
    const size_t got = source.read(chunk, sizeof(chunk));
    if (got == 0 || target.write(chunk, got) != got) { ok = false; break; }
  }
  source.close();
  target.close();
  return ok;
}

void handleApplyTheme(WebServer& server) {
  if (!server.hasArg("name")) {
    server.send(400, "text/plain", "No theme specified");
    return;
  }
  const String themeName = nameFromPath(server.arg("name"));
  if (!endsWith(themeName, ".css") || !storage::isSafeFileName(themeName.c_str())) {
    server.send(400, "text/plain", "Invalid theme file");
    return;
  }
  const String sourcePath = "/" + themeName;
  if (!storage::exists(sourcePath.c_str())) {
    server.send(404, "text/plain", "Theme not found");
    return;
  }
  if (!copyFile(sourcePath.c_str(), config::kActiveThemePath)) {
    server.send(500, "text/plain", "Failed to create global.css");
    return;
  }
  File themeFile = storage::openWrite(config::kThemeNamePath);
  if (themeFile) {
    themeFile.print(themeName);
    themeFile.close();
  }
  server.send(200, "text/plain", "OK");
}

void handleCurrentTheme(WebServer& server) {
  if (!storage::exists(config::kThemeNamePath)) {
    server.send(200, "text/plain", "None");
    return;
  }
  char buffer[80];
  if (!storage::readText(config::kThemeNamePath, buffer, sizeof(buffer), nullptr)) {
    server.send(500, "text/plain", "Error");
    return;
  }
  server.send(200, "text/plain", buffer);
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

void serveRequestedFile(WebServer& server) {
  String path = server.uri();
  if (endsWith(path, "/")) path += "index.html";
  streamFileOrError(server, path);
}

void registerRoutes(WebServer& server) {
  server.on("/", HTTP_GET, [&server]() { handleIndex(server); });

  // upload: the data handler runs while the file arrives, then the first handler redirects
  server.on("/upload", HTTP_POST, [&server]() { handleUploadDone(server); }, [&server]() { handleUploadData(server); });
  server.on("/api/files/upload", HTTP_POST, [&server]() { handleUploadDone(server); }, [&server]() { handleUploadData(server); });

  server.on("/listFiles", HTTP_GET, [&server]() { handleList(server); });
  server.on("/api/files", HTTP_GET, [&server]() { handleList(server); });
  server.on("/delete", HTTP_GET, [&server]() { handleDelete(server); });
  server.on("/api/files", HTTP_DELETE, [&server]() { handleDelete(server); });

  server.on("/applyTheme", HTTP_GET, [&server]() { handleApplyTheme(server); });
  server.on("/api/themes/apply", HTTP_POST, [&server]() { handleApplyTheme(server); });
  server.on("/getCurrentTheme", HTTP_GET, [&server]() { handleCurrentTheme(server); });
  server.on("/api/themes/current", HTTP_GET, [&server]() { handleCurrentTheme(server); });
}

}  // namespace web_files
