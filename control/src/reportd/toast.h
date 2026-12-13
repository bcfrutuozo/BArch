// A Windows notification, as the app "BArch" (Settings > System > Notifications mutes it).
#pragma once
#include <string>

namespace toast {

void setup();                                                        // once, before the first
// UTF-8, plain text. urgent: Windows 11's "urgent" scenario at high priority, through Do Not Disturb
bool show(const std::string &title, const std::string &body, bool urgent = false);

}  // namespace toast
