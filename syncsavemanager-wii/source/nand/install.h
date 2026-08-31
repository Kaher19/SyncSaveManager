#pragma once

#include <string>

class Connection;

// GET `id` from the PC over `c` and replace this Wii's NAND save with it (spec/SPEC-wii-client.md):
// SD backup first, then every frame streamed to /tmp/ssm and verified, attributes set there,
// then two renames swap it in. Returns "" on success, or a user-facing error message.
std::string installFromPc(Connection& c, const std::string& id);
