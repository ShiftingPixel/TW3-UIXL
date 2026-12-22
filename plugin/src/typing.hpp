// What the player types, as Windows makes characters of it (uixl.TextEntry), see typing.cpp.
#pragma once
#include <string>

namespace uixl {

// "start", "read", "take" (read with the unfinished word of an input method),
// "choose <n>" (read with that word of its list), "stop", "copy <text>",
// "at <x> <top> <bottom>" (place in typing.cpp); the answer goes back to Flash. Main thread only
std::string typing_command(const std::string& command);
void typing_stop();

}  // namespace uixl
