// A stand-in for the ESP32 WebServer: stores the routes and lets a test make requests.
#pragma once
#include <Arduino.h>
#include <FS.h>
#include <WiFi.h>
#include <functional>
#include <map>
#include <string>
#include <vector>
enum HTTPMethod { HTTP_ANY, HTTP_GET, HTTP_POST, HTTP_PUT, HTTP_DELETE };
enum HTTPUploadStatus { UPLOAD_FILE_START, UPLOAD_FILE_WRITE, UPLOAD_FILE_END, UPLOAD_FILE_ABORTED };
struct HTTPUpload { HTTPUploadStatus status; String filename; String name; String type; size_t totalSize; size_t currentSize; uint8_t buf[1436]; };
struct FakeResponse { int code = 0; String type; String body; std::map<String, String> headers; bool dropped = false; };
// The connection to the browser. stop() drops it, as on the ESP32.
// The address the request came in at (the own network's, or the home Wi-Fi's), set by a test
inline IPAddress& fakeRequestLocalIp() { static IPAddress a(192, 168, 1, 22); return a; }
struct FakeClient { bool stopped = false; void stop() { stopped = true; } IPAddress localIP() const { return fakeRequestLocalIp(); } };
class WebServer {
 public:
  FakeClient& client() { return client_; }
  typedef std::function<void(void)> THandlerFunction;
  WebServer(int = 80) {}
  void on(const char* uri, THandlerFunction h) { routes_.push_back({uri, HTTP_ANY, h, nullptr}); }
  void on(const char* uri, HTTPMethod m, THandlerFunction h) { routes_.push_back({uri, m, h, nullptr}); }
  void on(const char* uri, HTTPMethod m, THandlerFunction h, THandlerFunction up) { routes_.push_back({uri, m, h, up}); }
  void onNotFound(THandlerFunction h) { notFound_ = h; }
  void begin() {}
  void handleClient() {}
  String arg(const String& n) { auto it = args_.find(n); return it == args_.end() ? String("") : it->second; }
  bool hasArg(const String& n) { return args_.count(n) > 0; }
  String uri() { return uri_; }
  // Only headers asked for with collectHeaders() are kept, as on the ESP32. A test without web_server.cpp asks itself.
  static std::vector<String>& collected() { static std::vector<String> c; return c; }
  void collectHeaders(const char* keys[], size_t n) { collected().assign(keys, keys + n); }
  String header(const String& n) { for (auto& k : collected()) if (k == n) { auto it = headers_.find(n); return it == headers_.end() ? String("") : it->second; } return String(""); }
  String hostHeader() { auto it = headers_.find("Host"); return it == headers_.end() ? String("") : it->second; }
  void testHeaders(const std::map<String, String>& h) { headers_ = h; }   // sent with every request until changed
  HTTPUpload& upload() { return upload_; }
  void send(int code, const char* type, const String& body) { resp_.code = code; resp_.type = type ? type : ""; resp_.body = body; }
  void send(int code, const char* type, const char* body) { send(code, type, String(body ? body : "")); }
  void send(int code) { resp_.code = code; resp_.type = ""; resp_.body = ""; }
  void sendHeader(const String& n, const String& v) { resp_.headers[n] = v; }
  size_t streamFile(File& f, const String& type) { String body; uint8_t b[256]; size_t n; while ((n = f.read(b, sizeof(b))) > 0) body.append((const char*)b, n); resp_.code = 200; resp_.type = type; resp_.body = body; return body.size(); }
  // ---- test controls ----
  FakeResponse request(HTTPMethod m, const String& uri, const std::map<String, String>& args = {}, const String& body = "") {
    uri_ = uri; args_ = args; if (!body.empty()) args_["plain"] = body; resp_ = FakeResponse();
    for (auto& r : routes_) if (r.uri == uri && (r.method == HTTP_ANY || r.method == m)) { r.handler(); return resp_; }
    if (notFound_) notFound_(); else resp_.code = 404; return resp_; }
  FakeResponse upload(const String& uri, const String& filename, const String& data, long cutOff = -1) {
    uri_ = uri; resp_ = FakeResponse();
    for (auto& r : routes_) if (r.uri == uri && r.method == HTTP_POST && r.upload) {
      client_ = FakeClient();
      upload_.filename = filename; upload_.totalSize = 0; upload_.currentSize = 0; upload_.status = UPLOAD_FILE_START; r.upload();
      // a dropped connection: the ESP32 server aborts the upload and calls no handler
      if (client_.stopped) { upload_.status = UPLOAD_FILE_ABORTED; r.upload(); resp_.dropped = true; return resp_; }
      for (size_t i = 0; i < data.size(); i += 1000) { size_t n = std::min<size_t>(1000, data.size() - i); memcpy(upload_.buf, data.data() + i, n); upload_.currentSize = n; upload_.status = UPLOAD_FILE_WRITE; r.upload(); upload_.totalSize += n;
        if (cutOff >= 0 && (long)upload_.totalSize >= cutOff) { upload_.status = UPLOAD_FILE_ABORTED; r.upload(); resp_.dropped = true; return resp_; } }   // the connection is lost: no handler
      upload_.status = UPLOAD_FILE_END; r.upload(); r.handler(); return resp_; }
    resp_.code = 404; return resp_; }
  bool hasRoute(const String& uri, HTTPMethod m) { for (auto& r : routes_) if (r.uri == uri && (r.method == HTTP_ANY || r.method == m)) return true; return false; }
 private:
  struct Route { String uri; HTTPMethod method; THandlerFunction handler; THandlerFunction upload; };
  std::map<String, String> headers_; std::vector<Route> routes_; THandlerFunction notFound_; std::map<String, String> args_; String uri_; HTTPUpload upload_; FakeResponse resp_; FakeClient client_;
};
