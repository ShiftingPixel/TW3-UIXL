// What the player types, as Windows makes characters of it (uixl.TextEntry), see typing.cpp.
#pragma once
#include <string>

namespace uixl {

// "start", "read", "stop", "copy <text>"; the answer goes back to Flash. Main thread only
std::string typing_command(const std::string& command);
void typing_stop();

}  // namespace uixl
