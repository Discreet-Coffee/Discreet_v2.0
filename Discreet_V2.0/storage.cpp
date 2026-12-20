// ============================================================================
//  storage.cpp  -  the SD card. See storage.h for what each function promises.
// ============================================================================
#include "storage.h"

#include <Arduino.h>
#include <SD.h>
#include <SPI.h>
#include <string.h>

#include "config.h"
#include "pins.h"

namespace storage {

namespace {

constexpr size_t kMaxFileNameLen = 64;
constexpr size_t kCompareChunkBytes = 64;

bool s_mounted = false;

// True if the file on the card holds exactly these bytes.
bool fileHasContents(const char* path, const char* data, size_t length) {
  File f = SD.open(path, FILE_READ);
  if (!f || f.isDirectory()) return false;
  if (f.size() != length) {
    f.close();
    return false;
  }
  uint8_t chunk[kCompareChunkBytes];
  size_t done = 0;
  bool same = true;
  while (done < length && same) {
    size_t want = length - done;
    if (want > kCompareChunkBytes) want = kCompareChunkBytes;
    size_t got = f.read(chunk, want);
    if (got != want || memcmp(chunk, data + done, want) != 0) same = false;
    done += want;
  }
  f.close();
  return same;
}

}  // namespace

// ---------------------------------------------------------------------------
//  Mounting
// ---------------------------------------------------------------------------
bool begin() {
  if (s_mounted) return true;
  SPI.begin(pins::kSdSck, pins::kSdMiso, pins::kSdMosi, pins::kSdCs);
  s_mounted = SD.begin(pins::kSdCs);
  Serial.println(s_mounted ? "[storage] SD card initialized." : "[storage] SD card initialization failed!");
  return s_mounted;
}

void end() {
  SD.end();
  SPI.end();   // fully release the bus
  s_mounted = false;
  delay(config::kSdReleaseDelayMs);
}

bool isMounted() { return s_mounted; }

// ---------------------------------------------------------------------------
//  Simple file operations
// ---------------------------------------------------------------------------
bool exists(const char* path) { return s_mounted && SD.exists(path); }

bool remove(const char* path) { return s_mounted && SD.remove(path); }

bool rename(const char* from, const char* to) {
  if (!s_mounted || !SD.exists(from)) return false;
  if (SD.exists(to) && !SD.remove(to)) return false;
  return SD.rename(from, to);
}

bool readText(const char* path, char* buffer, size_t bufferSize, size_t* lengthOut) {
  if (!s_mounted || buffer == nullptr || bufferSize == 0) return false;
  File f = SD.open(path, FILE_READ);
  if (!f) return false;
  if (f.isDirectory()) {
    f.close();
    return false;
  }
  size_t size = f.size();
  if (size >= bufferSize) {            // does not fit, leave room for the zero
    f.close();
    return false;
  }
  size_t got = size > 0 ? f.read(reinterpret_cast<uint8_t*>(buffer), size) : 0;
  f.close();
  if (got != size) return false;
  buffer[got] = 0;
  if (lengthOut != nullptr) *lengthOut = got;
  return true;
}

bool writeText(const char* path, const char* data, size_t length) {
  if (!s_mounted) return false;
  if (SD.exists(path) && !SD.remove(path)) return false;   // always start from an empty file
  File f = SD.open(path, FILE_WRITE);
  if (!f) return false;
  size_t written = length > 0 ? f.write(reinterpret_cast<const uint8_t*>(data), length) : 0;
  f.close();                           // close also flushes to the card
  return written == length;
}

bool appendText(const char* path, const char* data, size_t length) {
  if (!s_mounted) return false;
  File f = SD.open(path, FILE_APPEND);
  if (!f) return false;
  size_t written = length > 0 ? f.write(reinterpret_cast<const uint8_t*>(data), length) : 0;
  f.close();
  return written == length;
}

// ---------------------------------------------------------------------------
//  Safe saving
// ---------------------------------------------------------------------------
bool writeAtomic(const char* path, const char* tempPath, const char* backupPath,
                 const char* data, size_t length) {
  if (!s_mounted) return false;

  // 1. Write the new data beside the old file. The old file is not touched.
  if (!writeText(tempPath, data, length)) {
    Serial.println("[storage] save failed: could not write the temporary file");
    if (SD.exists(tempPath)) SD.remove(tempPath);
    return false;
  }

  // 2. Read it back. If it is not exactly what we meant to write, stop here.
  if (!fileHasContents(tempPath, data, length)) {
    Serial.println("[storage] save failed: the temporary file did not read back correctly");
    SD.remove(tempPath);
    return false;
  }

  // 3. Keep the old file as the backup.
  if (SD.exists(path)) {
    if (SD.exists(backupPath) && !SD.remove(backupPath)) {
      Serial.println("[storage] save failed: could not replace the old backup");
      SD.remove(tempPath);
      return false;
    }
    if (!SD.rename(path, backupPath)) {
      Serial.println("[storage] save failed: could not make the backup");
      SD.remove(tempPath);
      return false;
    }
  }

  // 4. Put the new file in place.
  if (!SD.rename(tempPath, path)) {
    Serial.println("[storage] save failed: could not move the new file into place");
    if (!SD.exists(path) && SD.exists(backupPath)) SD.rename(backupPath, path);   // put the old one back
    return false;
  }
  return true;
}

bool readFirstValid(const char* const* paths, uint8_t pathCount, TextValidator isValid,
                    char* buffer, size_t bufferSize, uint8_t* usedIndex) {
  for (uint8_t i = 0; i < pathCount; i++) {
    size_t length = 0;
    if (!readText(paths[i], buffer, bufferSize, &length)) continue;
    if (isValid != nullptr && !isValid(buffer, length)) {
      Serial.printf("[storage] %s is not usable\n", paths[i]);
      continue;
    }
    if (usedIndex != nullptr) *usedIndex = i;
    return true;
  }
  return false;
}

// ---------------------------------------------------------------------------
//  For the web file manager and the web server
// ---------------------------------------------------------------------------
File openRead(const char* path) {
  if (!s_mounted) return File();
  return SD.open(path, FILE_READ);
}

File openWrite(const char* path) {
  if (!s_mounted) return File();
  if (SD.exists(path) && !SD.remove(path)) return File();
  return SD.open(path, FILE_WRITE);
}

void forEachFile(ListCallback callback, void* context) { forEachFileIn("/", callback, context); }

void forEachFileIn(const char* folder, ListCallback callback, void* context) {
  if (!s_mounted || callback == nullptr || folder == nullptr) return;
  File dir = SD.open(folder);
  if (!dir) return;
  if (!dir.isDirectory()) { dir.close(); return; }
  File entry = dir.openNextFile();
  while (entry) {
    if (!entry.isDirectory()) {
      // just the name, whether the card library gives "name" or "/folder/name"
      const char* name = entry.name();
      const char* slash = strrchr(name, '/');
      callback(slash ? slash + 1 : name, entry.size(), context);
    }
    entry.close();
    entry = dir.openNextFile();
  }
  dir.close();
}

bool makeFolder(const char* path) {
  if (!s_mounted || path == nullptr) return false;
  if (SD.exists(path)) {
    File f = SD.open(path);
    const bool isDir = f && f.isDirectory();
    if (f) f.close();
    return isDir;
  }
  return SD.mkdir(path);
}

bool isSafeFileName(const char* name) {
  if (name == nullptr) return false;
  size_t length = strlen(name);
  if (length == 0 || length > kMaxFileNameLen) return false;
  if (name[0] == '.') return false;
  if (name[length - 1] == '.' || name[length - 1] == ' ') return false;   // the card drops these: "config.json." opens config.json
  for (size_t i = 0; i < length; i++) {
    char c = name[i];
    bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
              c == ' ' || c == '.' || c == '-' || c == '_';
    if (!ok) return false;
  }
  return strstr(name, "..") == nullptr;
}

}  // namespace storage
