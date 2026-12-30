// The SD card. Main loop only, never from a task. Every function is safe with no card: it reports failure.
// Paths start with "/": the top folder, or /profiles.
#pragma once

#include <FS.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace storage {

//  Mounting

// Starts the SPI bus and mounts the card. Returns true if the card is usable.
// Safe to call again when already mounted.
bool begin();

// Unmounts the card and releases the bus. Starting Wi-Fi while the card is running breaks the card.
void end();

bool isMounted();

//  Simple file operations
bool exists(const char* path);
bool remove(const char* path);

// Renames a file. If the target already exists it is removed first (the card's
// library cannot rename over an existing file).
bool rename(const char* from, const char* to);

// Reads a whole small file into the buffer and adds a terminating zero.
// Returns false if the file is missing or does not fit. lengthOut may be null.
bool readText(const char* path, char* buffer, size_t bufferSize, size_t* lengthOut);

// Replaces the file's contents. NOT power-cut safe. Use writeAtomic for anything
// that matters.
bool writeText(const char* path, const char* data, size_t length);

// Adds to the end of the file (creating it if needed). For logs. False if it could not.
bool appendText(const char* path, const char* data, size_t length);

// ---- Safe saving: a power cut never leaves the machine without a complete copy ----
// The new data goes to tempPath and is read back; path becomes backupPath; tempPath becomes path.
bool writeAtomic(const char* path, const char* tempPath, const char* backupPath,
                 const char* data, size_t length);

// Checks that file text is usable (for example, that it is complete JSON).
typedef bool (*TextValidator)(const char* text, size_t length);

// Start-up recovery. Tries each path in order and uses the first file that
// exists, fits in the buffer and passes the validator. usedIndex says which
// path won (0 = the first one given). Returns false if none was usable.
bool readFirstValid(const char* const* paths, uint8_t pathCount, TextValidator isValid,
                    char* buffer, size_t bufferSize, uint8_t* usedIndex);

//  For the web file manager and the web server
File openRead(const char* path);
File openWrite(const char* path);   // creates the file, or replaces it

// Writes a piece of text (no end-of-line added) to a file opened with openWrite.
inline void writeString(File& f, const char* text) { f.write(reinterpret_cast<const uint8_t*>(text), strlen(text)); }

// Calls the function once for every file in the top folder (folders are
// skipped). Used to list the files.
typedef void (*ListCallback)(const char* name, size_t sizeBytes, void* context);
void forEachFile(ListCallback callback, void* context);
// The same for the files in one folder, for example "/profiles". The name passed
// to the callback is just the file name.
void forEachFileIn(const char* folder, ListCallback callback, void* context);

// Makes a folder in the top folder, for example "/profiles". True if it exists
// afterwards (also when it was already there). False if the name is taken by a file.
bool makeFolder(const char* path);

// Letters, digits, space, dot, dash and underscore, up to 64, no slashes and no dot first: a name can't reach outside its folder.
bool isSafeFileName(const char* name);

}  // namespace storage
