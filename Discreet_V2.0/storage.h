// ============================================================================
//  storage.h  -  the SD card: mounting it, reading, writing and safe saving
//
//  Everything that touches the SD card goes through this module, so the rest of
//  the firmware never needs to know how the card is wired or started.
//
//  Rules for the whole firmware:
//    - Only the main loop uses the card. It is never touched from a task.
//    - Every function is safe to call when the card is missing. It simply
//      reports failure.
//    - Paths always start with "/". They name a file in the top folder, or in
//      the one sub-folder the firmware uses: /profiles (pressure profiles).
// ============================================================================
#pragma once

#include <FS.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace storage {

// ---------------------------------------------------------------------------
//  Mounting
// ---------------------------------------------------------------------------

// Starts the SPI bus and mounts the card. Returns true if the card is usable.
// Safe to call again when already mounted.
bool begin();

// Unmounts the card and fully releases the SPI bus, then waits a moment.
// Wi-Fi must be started with the card unmounted. Starting Wi-Fi while the card
// is running breaks the card, which is why the prototype starts it, stops it,
// starts Wi-Fi, then starts it again. That order is kept.
void end();

bool isMounted();

// ---------------------------------------------------------------------------
//  Simple file operations
// ---------------------------------------------------------------------------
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

// ---------------------------------------------------------------------------
//  Safe saving  (used for config.json)
//
//  At every moment during a save, at least one complete, valid copy of the data
//  exists on the card, so a power cut can never leave the machine without
//  settings:
//    1. the new data is written to tempPath      (path itself is not touched)
//    2. it is read back and compared             (a failed write stops here)
//    3. the old backup is removed, then path is renamed to backupPath
//    4. tempPath is renamed to path
//  If step 1 or 2 fails, nothing has changed and false is returned.
// ---------------------------------------------------------------------------
bool writeAtomic(const char* path, const char* tempPath, const char* backupPath,
                 const char* data, size_t length);

// Checks that file text is usable (for example, that it is complete JSON).
typedef bool (*TextValidator)(const char* text, size_t length);

// Start-up recovery. Tries each path in order and uses the first file that
// exists, fits in the buffer and passes the validator. usedIndex says which
// path won (0 = the first one given). Returns false if none was usable.
bool readFirstValid(const char* const* paths, uint8_t pathCount, TextValidator isValid,
                    char* buffer, size_t bufferSize, uint8_t* usedIndex);

// ---------------------------------------------------------------------------
//  For the web file manager and the web server
// ---------------------------------------------------------------------------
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

// Accepts plain file names only: letters, digits, space, dot, dash and
// underscore, up to 64 characters, not starting with a dot, no slashes. Used
// before any upload or delete so a name can never reach outside
// the top folder.
bool isSafeFileName(const char* name);

}  // namespace storage
