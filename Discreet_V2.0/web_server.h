// The HTTP server. Joins the routes of web_api, web_files, flow_lab, opv_check and install_test.
#pragma once

namespace web_server {

void begin();
void handleClient();     // every pass of the main loop

}  // namespace web_server
