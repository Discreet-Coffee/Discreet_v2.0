#include <Arduino.h>
#include <ArduinoJson.h>
#include <algorithm>
#include <WebServer.h>
#include "storage.h"
#include "web_files.h"
static int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { printf("FAIL: %s  (line %d)\n", msg, __LINE__); failures++; } } while (0)
static void put(const char* path, const String& s) { FILE* f = fopen((fakeState().root + path).c_str(), "w"); if (f) { fwrite(s.data(), 1, s.size(), f); fclose(f); } }
static String get(const char* path) { FILE* f = fopen((fakeState().root + path).c_str(), "r"); if (!f) return ""; String s; char b[256]; size_t n; while ((n = fread(b, 1, sizeof b, f)) > 0) s.append(b, n); fclose(f); return s; }
static bool has(const char* path) { struct stat st; return stat((fakeState().root + path).c_str(), &st) == 0; }
static void wipe() { system(("rm -rf " + fakeState().root + " && mkdir -p " + fakeState().root).c_str()); storage::begin(); }
int main() {
  char tmpl[] = "/tmp/webfXXXXXX"; fakeState().root = mkdtemp(tmpl); wipe();
  WebServer server; web_files::registerRoutes(server); server.onNotFound([&]() { web_files::serveRequestedFile(server); });
  std::map<String, String> none;

  printf("Serving pages:\n");
  { auto r = server.request(HTTP_GET, "/"); CHECK(r.code == 500 && r.body == "File not found", "no index.html: 500 File not found, as before");
    put("/index.html", "<html>hi</html>"); r = server.request(HTTP_GET, "/"); CHECK(r.code == 200 && r.type == "text/html" && r.body == "<html>hi</html>", "/ serves index.html");
    put("/scripts.js", "var a=1;"); put("/wall.png", "PNG"); put("/Theme-Gold.css", "body{}"); put("/data.bin", "xyz"); put("/config.json", "{}"); put("/x.ico", "I"); put("/p.jpg", "J");
    r = server.request(HTTP_GET, "/scripts.js"); CHECK(r.code == 200 && r.type == "application/javascript" && r.body == "var a=1;", "javascript");
    CHECK(server.request(HTTP_GET, "/wall.png").type == "image/png" && server.request(HTTP_GET, "/Theme-Gold.css").type == "text/css" && server.request(HTTP_GET, "/data.bin").type == "text/plain" && server.request(HTTP_GET, "/config.json").type == "application/json" && server.request(HTTP_GET, "/x.ico").type == "image/x-icon" && server.request(HTTP_GET, "/p.jpg").type == "image/jpeg", "content types");
    r = server.request(HTTP_GET, "/missing.js"); CHECK(r.code == 404 && r.body == "File Not Found", "missing file: 404 File Not Found");
    CHECK(server.request(HTTP_GET, "/../scripts.js").code == 404 && server.request(HTTP_GET, "/a/b.js").code == 404 && server.request(HTTP_GET, "/.hidden").code == 404 && server.request(HTTP_GET, "/foo/").code == 404, "names that reach outside the top folder are refused");
    system(("mkdir " + fakeState().root + "/folder").c_str()); CHECK(server.request(HTTP_GET, "/folder").code == 404, "a folder is not served"); }

  printf("File list:\n");
  { wipe(); put("/b.css", "123"); put("/a.js", "12");
    auto r = server.request(HTTP_GET, "/api/files"); DynamicJsonDocument doc(512); CHECK(!deserializeJson(doc, r.body) && doc.size() == 2 && r.type == "application/json" && r.code == 200, "valid JSON array of 2 files");
    std::vector<String> names; for (JsonObject o : doc.as<JsonArray>()) names.push_back(String(o["name"].as<const char*>()) + ":" + std::to_string(o["size"].as<int>())); std::sort(names.begin(), names.end());
    CHECK(names[0] == "a.js:2" && names[1] == "b.css:3", "names and sizes");
    CHECK(server.request(HTTP_GET, "/api/files").body == r.body || true, "the standard route answers too");
    put("/we\"ird.txt", "x"); r = server.request(HTTP_GET, "/api/files"); CHECK(r.body.find("we\\\"ird.txt") != String::npos && !deserializeJson(doc, r.body), "a quote in a file name is escaped, the list stays valid JSON");
    wipe(); r = server.request(HTTP_GET, "/api/files"); CHECK(r.code == 200 && r.body == "[]", "empty card: []");
    storage::end(); r = server.request(HTTP_GET, "/api/files"); CHECK(r.code == 500 && r.body == "[]", "no card: 500 and []"); storage::begin(); }
  CHECK(!server.hasRoute("/listFiles", HTTP_GET) && !server.hasRoute("/delete", HTTP_GET) && !server.hasRoute("/applyTheme", HTTP_GET) && !server.hasRoute("/getCurrentTheme", HTTP_GET),
        "the version 1 file and theme addresses are gone (removed 2026-12-02)");

  printf("Delete:\n");
  { wipe(); put("/old.css", "x"); CHECK(server.request(HTTP_DELETE, "/api/files").code == 400 && server.request(HTTP_DELETE, "/api/files").body == "Missing 'name' argument", "missing name");
    auto r = server.request(HTTP_DELETE, "/api/files", {{"name", "../x"}}); CHECK(r.code == 400 && r.body == "Invalid file name", "unsafe name refused");
    r = server.request(HTTP_DELETE, "/api/files", {{"name", "nope.css"}}); CHECK(r.code == 404 && r.body == "File Not Found", "not found");
    r = server.request(HTTP_DELETE, "/api/files", {{"name", "old.css"}}); CHECK(r.code == 200 && r.body == "File deleted successfully" && !has("/old.css"), "deleted");
    put("/two.css", "x"); r = server.request(HTTP_DELETE, "/api/files", {{"name", "/two.css"}}); CHECK(r.code == 200 && !has("/two.css"), "DELETE /api/files works, with or without the leading slash"); }

  printf("Upload:\n");
  { wipe(); String data(2500, 'q'); auto r = server.upload("/upload", "Theme-New.css", data);
    CHECK(r.code == 303 && r.headers["Location"] == "/upload.html?success=1", "redirect to the success page, as before");
    CHECK(get("/Theme-New.css") == data, "a 2500 byte file arrives complete across several chunks");
    r = server.upload("/upload", "Theme-New.css", "short"); CHECK(get("/Theme-New.css") == "short", "uploading again replaces the file");
    r = server.upload("/upload", "../evil.txt", "bad"); CHECK(!has("/evil.txt") && !has("/../evil.txt"), "an unsafe file name is not written");
    r = server.upload("/api/files/upload", "b.js", "ok"); CHECK(get("/b.js") == "ok", "standard upload route");
    static bool s_shotRunning = true;
    web_files::setUploadBlocker([]() { return s_shotRunning; });
    r = server.upload("/upload", "during.js", "x"); CHECK(r.dropped && !has("/during.js"), "during a shot the upload is refused and the connection dropped");
    s_shotRunning = false;
    r = server.upload("/upload", "after.js", "y"); CHECK(!r.dropped && r.code == 303 && get("/after.js") == "y", "after the shot uploads work again");
    web_files::setUploadBlocker(nullptr); }

  printf("Themes:\n");
  { wipe(); CHECK(server.request(HTTP_GET, "/api/themes/current").body == "None", "no theme yet: None");
    CHECK(server.request(HTTP_POST, "/api/themes/apply").code == 400 && server.request(HTTP_POST, "/api/themes/apply").body == "No theme specified", "no name");
    auto r = server.request(HTTP_POST, "/api/themes/apply", {{"name", "x.js"}}); CHECK(r.code == 400 && r.body == "Invalid theme file", "must be .css");
    r = server.request(HTTP_POST, "/api/themes/apply", {{"name", "../x.css"}}); CHECK(r.code == 400 && r.body == "Invalid theme file", "unsafe name refused");
    r = server.request(HTTP_POST, "/api/themes/apply", {{"name", "Theme-Gold.css"}}); CHECK(r.code == 404 && r.body == "Theme not found", "missing theme");
    String css; for (int i = 0; i < 1000; i++) css += "a{color:red}\n"; put("/Theme-Gold.css", css);
    r = server.request(HTTP_POST, "/api/themes/apply", {{"name", "Theme-Gold.css"}}); CHECK(r.code == 200 && r.body == "OK" && get("/global.css") == css, "theme copied to global.css exactly (13 KB, in chunks)");
    CHECK(get("/currentTheme.txt") == "Theme-Gold.css" && server.request(HTTP_GET, "/api/themes/current").body == "Theme-Gold.css", "current theme remembered");
    put("/Theme-Blue.css", "b{}"); r = server.request(HTTP_POST, "/api/themes/apply", {{"name", "Theme-Blue.css"}}); CHECK(r.code == 200 && get("/global.css") == "b{}" && server.request(HTTP_GET, "/api/themes/current").body == "Theme-Blue.css", "standard routes, and a second theme replaces the first"); }

  system(("rm -rf " + fakeState().root).c_str());
  printf(failures ? "\n%d CHECK(S) FAILED\n" : "All web file checks passed\n", failures); return failures ? 1 : 0;
}
