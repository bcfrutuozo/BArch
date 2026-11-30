// A Windows notification, as the app "BArch" (Settings > System > Notifications mutes it).
#pragma once
#include <string>

namespace toast {

void setup();                                                        // once, before the first
bool show(const std::string &title, const std::string &body);        // UTF-8, plain text

}  // namespace toast
