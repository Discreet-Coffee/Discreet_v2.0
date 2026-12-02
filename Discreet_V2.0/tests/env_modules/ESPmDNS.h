#pragma once
struct MdnsClass { bool begin(const char*) { return true; } };
static MdnsClass MDNS;
