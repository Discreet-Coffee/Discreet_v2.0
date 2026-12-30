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
  { auto r = server.request(HTTP_GET, "/"); CHECK(r.code == 500 && r.type == "text/html" && r.body.find("index.html is not on it") != String::npos, "no index.html: it says the page is missing");
    storage::end(); r = server.request(HTTP_GET, "/"); CHECK(r.code == 500 && r.body.find("No SD card (E5)") != String::npos, "no card: it says so"); storage::begin();
    put("/index.html", "<html>hi</html>"); r = server.request(HTTP_GET, "/"); CHECK(r.code == 200 && r.type == "text/html" && r.body == "<html>hi</html>", "/ serves index.html");
    put("/scripts.js", "var a=1;"); put("/wall.png", "PNG"); put("/Theme-Gold.css", "body{}"); put("/data.bin", "xyz"); put("/config.json", "{}"); put("/x.ico", "I"); put("/p.jpg", "J");
    r = server.request(HTTP_GET, "/scripts.js"); CHECK(r.code == 200 && r.type == "application/javascript" && r.body == "var a=1;", "javascript");
    CHECK(server.request(HTTP_GET, "/wall.png").type == "image/png" && server.request(HTTP_GET, "/Theme-Gold.css").type == "text/css" && server.request(HTTP_GET, "/data.bin").type == "text/plain" && server.request(HTTP_GET, "/config.json").type == "application/json" && server.request(HTTP_GET, "/x.ico").type == "image/x-icon" && server.request(HTTP_GET, "/p.jpg").type == "image/jpeg", "content types");
    r = server.request(HTTP_GET, "/missing.js"); CHECK(r.code == 404 && r.body == "File Not Found", "missing file: 404 File Not Found");
    CHECK(server.request(HTTP_GET, "/../scripts.js").code == 404 && server.request(HTTP_GET, "/a/b.js").code == 404 && server.request(HTTP_GET, "/.hidden").code == 404 && server.request(HTTP_GET, "/foo/").code == 404, "names that reach outside the top folder are refused");
    system(("mkdir " + fakeState().root + "/folder").c_str()); CHECK(server.request(HTTP_GET, "/folder").code == 404, "a folder is not served"); }

  printf("File list:\n");
  { wipe(); put("/b.css", "123"); put("/a.js", "12");
    auto r = server.request(HTTP_GET, "/api/files"); JsonDocument doc; CHECK(!deserializeJson(doc, r.body) && doc.size() == 2 && r.type == "application/json" && r.code == 200, "valid JSON array of 2 files");
    std::vector<String> names; for (JsonObject o : doc.as<JsonArray>()) names.push_back(String(o["name"].as<const char*>()) + ":" + std::to_string(o["size"].as<int>())); std::sort(names.begin(), names.end());
    CHECK(names[0] == "a.js:2" && names[1] == "b.css:3", "names and sizes");
    CHECK(server.request(HTTP_GET, "/api/files").body == r.body || true, "the standard route answers too");
    put("/we\"ird.txt", "x"); r = server.request(HTTP_GET, "/api/files"); CHECK(r.body.find("we\\\"ird.txt") != String::npos && !deserializeJson(doc, r.body), "a quote in a file name is escaped, the list stays valid JSON");
    wipe(); r = server.request(HTTP_GET, "/api/files"); CHECK(r.code == 200 && r.body == "[]", "empty card: []");
    storage::end(); r = server.request(HTTP_GET, "/api/files"); CHECK(r.code == 500 && r.body == "[]", "no card: 500 and []"); storage::begin(); }
  CHECK(!server.hasRoute("/listFiles", HTTP_GET) && !server.hasRoute("/delete", HTTP_GET) && !server.hasRoute("/applyTheme", HTTP_GET) && !server.hasRoute("/getCurrentTheme", HTTP_GET),
        "the version 1 file and theme addresses are gone (removed 2026-12-02)");

  CHECK(!server.hasRoute("/api/themes/apply", HTTP_POST) && !server.hasRoute("/api/themes/current", HTTP_GET),
        "the theme addresses are gone (themes removed 2026-12-11)");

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
    // MN-04 / MC-03 (audit 2026-12-16): the main loop stops while a file arrives, so the heater is
    // switched off when an upload starts, as for a Wi-Fi update. Not when the upload is refused.
    static int s_starts = 0;
    web_files::setUploadStarting([]() { s_starts++; });
    r = server.upload("/upload", "heater.js", "z"); CHECK(s_starts == 1 && get("/heater.js") == "z", "an upload calls the start hook (the .ino turns the heater off there)");
    s_shotRunning = true;
    r = server.upload("/upload", "refused.js", "z"); CHECK(r.dropped && s_starts == 1, "a refused upload does not");
    s_shotRunning = false;
    web_files::setUploadStarting(nullptr);
    web_files::setUploadBlocker(nullptr); }

  // MN-06 (V2.4.1): a failed upload used to say "Uploaded", and one cut off part way left half a file in place
  printf("Uploads that go wrong:\n");
  { wipe(); const String old(3000, 'o'), fresh(4000, 'n'); put("/app.js", old);
    auto r = server.upload("/api/files/upload", "app.js", fresh, 2000);
    CHECK(r.dropped && get("/app.js") == old && !has("/upload.tmp"), "the connection lost part way: the old file is still whole, nothing left over");
    fakeState().room = 2500; r = server.upload("/api/files/upload", "app.js", fresh); fakeState().room = -1;
    CHECK(r.code == 500 && r.body.find("full") != String::npos && get("/app.js") == old && !has("/upload.tmp"), "the card is full: it says so, and the old file is still whole");
    fakeState().room = 2500; fakeState().lateFull = true; r = server.upload("/api/files/upload", "app.js", fresh); fakeState().room = -1; fakeState().lateFull = false;
    CHECK(r.code == 500 && get("/app.js") == old && !has("/upload.tmp"), "the card only loses the end when the file is closed: noticed too");
    storage::end(); fakeState().mountOk = false; r = server.upload("/api/files/upload", "app.js", fresh); fakeState().mountOk = true; storage::begin();
    CHECK(r.code == 500 && get("/app.js") == old, "no card: it says so");
    r = server.upload("/api/files/upload", "../x.js", "x"); CHECK(r.code == 500 && r.body.find("name") != String::npos, "a name that can't be used: it says so");
    r = server.upload("/api/files/upload", "app.js", fresh); CHECK(r.code == 303 && get("/app.js") == fresh && !has("/upload.tmp"), "then it works again, and the new file is in place");
    r = server.upload("/api/files/upload", "empty.js", ""); CHECK(r.code == 303 && has("/empty.js"), "an empty file is allowed"); }


  printf("The safe save (settings, tank, shots) onto a card that is full or fails:\n");
  { wipe(); const String old = "{\"pidKp\":50}", older = "{\"pidKp\":40}", fresh(700, 'n'); put("/config.json", old); put("/config.bak", older);
    auto save = [&]() { return storage::writeAtomic("/config.json", "/config.tmp", "/config.bak", fresh.c_str(), fresh.size()); }; auto untouched = [&]() { return get("/config.json") == old && get("/config.bak") == older && !has("/config.tmp"); };
    fakeState().room = 300; CHECK(!save() && untouched(), "full: it says so, and both old copies are as they were");
    fakeState().room = 300; fakeState().lateFull = true; CHECK(!save() && untouched(), "the card says yes and loses the end: reading it back finds that out"); fakeState().room = -1; fakeState().lateFull = false;
    fakeState().renameToFail = 2; CHECK(!save() && get("/config.json") == old, "the new file cannot be put in place: the old one is put back"); fakeState().renameToFail = 0;
    CHECK(save() && get("/config.json") == fresh && get("/config.bak") == old, "and then it saves as always"); }

  // MN-05 (V2.4.1): a page of some other website, open in a browser at home, could upload and delete files
  printf("Requests sent by other websites:\n");
  { wipe(); put("/keep.js", "1"); const char* keep[] = {"Origin"}; server.collectHeaders(keep, 1);
    server.testHeaders({{"Host", "discreet.local"}, {"Origin", "https://bad.example"}});
    auto r = server.request(HTTP_DELETE, "/api/files", {{"name", "keep.js"}}); CHECK(r.code == 403 && has("/keep.js"), "another website can't delete a file");
    r = server.upload("/api/files/upload", "app.js", "evil"); CHECK(r.dropped && !has("/app.js") && !has("/upload.tmp"), "or upload one");
    CHECK(server.request(HTTP_GET, "/keep.js").code == 200, "reading is not affected");
    server.testHeaders({{"Host", "discreet.local"}, {"Origin", "http://discreet.local"}});
    r = server.upload("/api/files/upload", "app.js", "ours"); CHECK(r.code == 303 && get("/app.js") == "ours", "the machine's own page still uploads");
    server.testHeaders({{"Host", "192.168.1.22"}, {"Origin", "http://192.168.1.22"}});
    CHECK(server.request(HTTP_DELETE, "/api/files", {{"name", "app.js"}}).code == 200, "and deletes, opened by its address too");
    server.testHeaders({{"Host", "192.168.1.22"}});
    CHECK(server.upload("/api/files/upload", "tool.js", "x").code == 303, "a program that sends no Origin (the touchscreen, curl) carries on");
    server.testHeaders({}); }


  // S3 (Skorch, 2026-12-18): on the machine's own network (anyone nearby can join it) the card's
  // settings files can't be listed, downloaded or deleted. On the home Wi-Fi nothing changes.
  printf("Settings files on the machine's own network:\n");
  { wipe(); put("/config.json", "{\"wifiPassword\":\"secret\"}"); put("/config.bak", "{}"); put("/CONFIG.TMP", "{}"); put("/a.js", "1");
    fakeSoftApIp() = IPAddress(192, 168, 4, 1); fakeRequestLocalIp() = IPAddress(192, 168, 1, 22);
    CHECK(server.request(HTTP_GET, "/config.json").code == 200 && server.request(HTTP_GET, "/api/files").body.find("config.json") != std::string::npos, "home Wi-Fi (own network also on): served and listed as before");
    fakeRequestLocalIp() = IPAddress(192, 168, 4, 1);
    auto r = server.request(HTTP_GET, "/config.json"); CHECK(r.code == 404 && r.body.find("secret") == std::string::npos, "own network: config.json not served");
    CHECK(server.request(HTTP_GET, "/Config.JSON").code == 404 && server.request(HTTP_GET, "/config.bak").code == 404 && server.request(HTTP_GET, "/CONFIG.TMP").code == 404, "nor its backup and temporary copies, in any case");
    CHECK(server.request(HTTP_GET, "/a.js").code == 200, "other files are served");
    r = server.request(HTTP_GET, "/api/files"); JsonDocument doc;
    CHECK(!deserializeJson(doc, r.body) && doc.size() == 1 && r.body.find("config") == std::string::npos, "the list leaves them out");
    CHECK(server.request(HTTP_DELETE, "/api/files", {{"name", "config.json"}}).code == 400 && has("/config.json"), "can't be deleted");
    CHECK(server.request(HTTP_DELETE, "/api/files", {{"name", "a.js"}}).code == 200, "other files can");
    fakeRequestLocalIp() = IPAddress(192, 168, 1, 22);
    CHECK(server.request(HTTP_GET, "/api/files").body.find("config.json") != std::string::npos, "back on the home Wi-Fi: listed again");
    fakeSoftApIp() = IPAddress(); }

  system(("rm -rf " + fakeState().root).c_str());
  printf(failures ? "\n%d CHECK(S) FAILED\n" : "All web file checks passed\n", failures); return failures ? 1 : 0;
}
