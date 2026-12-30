// Stand-ins for the Arduino SD library, backed by a real folder, with power-cut injection.
#pragma once
#include <dirent.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <memory>
#include <string>
#include <vector>

#define FILE_READ "r"
#define FILE_WRITE "w"
#define FILE_APPEND "a"

inline uint32_t& fakeNow() { static uint32_t t = 0; return t; }
inline void delay(unsigned long ms) { fakeNow() += (uint32_t)ms; }
struct PowerCut {};
// room: bytes the card still has space for (-1 = plenty). lateFull: it takes a write that does not fit and loses it later, as a buffer does
struct FakeState { std::string root; long ops = 0; long cutAt = -1; bool mountOk = true; long room = -1; bool lateFull = false; int renameToFail = 0; };   // renameToFail: 1 = the next rename fails, 2 = the one after it
inline FakeState& fakeState() { static FakeState s; return s; }
inline void tick() { FakeState& s = fakeState(); long n = s.ops++; if (s.cutAt == n) throw PowerCut(); }
inline std::string fullPath(const char* p) { return fakeState().root + p; }

class File {
 public:
  File() {}
  File(std::shared_ptr<FILE> f, const std::string& p) : fp_(f), path_(p), valid_(true) {}
  static File dir(const std::string& p) { File f; f.valid_ = true; f.path_ = p; f.isDir_ = true;
    DIR* d = opendir(p.c_str()); if (d) { while (dirent* e = readdir(d)) { std::string n = e->d_name; if (n != "." && n != "..") f.names_.push_back(n); } closedir(d); } return f; }
  operator bool() const { return valid_; }
  bool isDirectory() const { if (isDir_) return true; struct stat st; return stat(path_.c_str(), &st) == 0 && S_ISDIR(st.st_mode); }
  size_t size() const { struct stat st; return stat(path_.c_str(), &st) == 0 ? (size_t)st.st_size : 0; }
  size_t read(uint8_t* b, size_t n) { return fp_ ? fread(b, 1, n, fp_.get()) : 0; }
  size_t write(const uint8_t* b, size_t n) {
    FakeState& s = fakeState(); long k = s.ops++;
    if (s.cutAt == k) { size_t half = n / 2; if (fp_) { fwrite(b, 1, half, fp_.get()); fflush(fp_.get()); } throw PowerCut(); }   // torn write
    const size_t fits = (s.room >= 0 && (long)n > s.room) ? (size_t)s.room : n; if (s.room >= 0) s.room -= (long)fits;
    size_t w = fp_ ? fwrite(b, 1, fits, fp_.get()) : 0; if (fp_) fflush(fp_.get()); return s.lateFull ? n : w; }
  void close() { fp_.reset(); valid_ = false; }
  int available() { if (!fp_) return 0; long cur = ftell(fp_.get()); long sz = (long)size(); return (int)(sz - cur); }
  size_t print(const std::string& t) { return write((const uint8_t*)t.data(), t.size()); }
  const char* name() const { size_t i = path_.find_last_of('/'); name_ = (i == std::string::npos) ? path_ : path_.substr(i + 1); return name_.c_str(); }
  File openNextFile() { if (!isDir_ || idx_ >= names_.size()) return File(); std::string p = path_ + "/" + names_[idx_++];
    struct stat st; if (stat(p.c_str(), &st) != 0) return File(); if (S_ISDIR(st.st_mode)) return File::dir(p);
    return File(std::shared_ptr<FILE>(fopen(p.c_str(), "r"), [](FILE* f) { if (f) fclose(f); }), p); }
 private:
  std::shared_ptr<FILE> fp_; std::string path_; bool valid_ = false; bool isDir_ = false; std::vector<std::string> names_; size_t idx_ = 0; mutable std::string name_;
};

struct SDClass {
  bool begin(uint8_t) { return fakeState().mountOk; }
  void end() {}
  bool exists(const char* p) { struct stat st; return stat(fullPath(p).c_str(), &st) == 0; }
  bool remove(const char* p) { tick(); return unlink(fullPath(p).c_str()) == 0; }
  bool rename(const char* a, const char* b) { tick(); int& n = fakeState().renameToFail; if (n > 0 && --n == 0) return false; if (exists(b)) return false; return ::rename(fullPath(a).c_str(), fullPath(b).c_str()) == 0; }
  bool mkdir(const char* p) { tick(); return ::mkdir(fullPath(p).c_str(), 0755) == 0; }
  File open(const char* p, const char* mode = FILE_READ) {
    std::string fp = fullPath(p);
    if (strcmp(p, "/") == 0) return File::dir(fakeState().root);
    if (mode[0] == 'w' || mode[0] == 'a') { tick(); FILE* f = fopen(fp.c_str(), mode[0] == 'a' ? "a" : "w"); return f ? File(std::shared_ptr<FILE>(f, [](FILE* x) { fclose(x); }), fp) : File(); }
    struct stat st; if (stat(fp.c_str(), &st) != 0) return File();
    if (S_ISDIR(st.st_mode)) return File::dir(fp);
    FILE* f = fopen(fp.c_str(), "r"); return f ? File(std::shared_ptr<FILE>(f, [](FILE* x) { fclose(x); }), fp) : File(); }
};
inline SDClass& sdInstance() { static SDClass s; return s; }
#define SD sdInstance()

struct SPIClass { void begin(int, int, int, int) {} void end() {} };
inline SPIClass& spiInstance() { static SPIClass s; return s; }
#define SPI spiInstance()

struct SerialClass { void print(const char* s) { if (verbose) ::printf("%s", s); } void println(const std::string& s) { if (verbose) ::printf("  [serial] %s\n", s.c_str()); } void println(const char* s) { if (verbose) ::printf("  [serial] %s\n", s); }
  void printf(const char* f, ...) { if (!verbose) return; va_list a; va_start(a, f); ::printf("  [serial] "); vprintf(f, a); va_end(a); }
  void begin(int) {}
  bool verbose = false; };
inline SerialClass& serialInstance() { static SerialClass s; return s; }
#define Serial serialInstance()

