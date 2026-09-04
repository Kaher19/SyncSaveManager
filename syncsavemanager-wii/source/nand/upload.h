#pragma once

#include <string>

class Connection;

// Sends this Wii's NAND save `id` to the PC with PUT. Reads the save twice (hash pass, send pass)
// so it never has to fit in RAM. Returns "" on success, or a user-facing error message.
std::string uploadToPc(Connection& c, const std::string& id);
