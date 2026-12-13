#include "toast.h"

#include <windows.h>

#include <winrt/Windows.Data.Xml.Dom.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.UI.Notifications.h>

namespace toast {
namespace {
constexpr const wchar_t *kApp = L"BArch.Control";

// at a character's beginning: half of one is not UTF-8
std::string shorten(const std::string &s) {
    size_t n = 400;
    if (s.size() <= n) return s;
    while (n > 0 && (static_cast<unsigned char>(s[n]) & 0xC0) == 0x80) n--;
    return s.substr(0, n) + "...";
}
}

void setup() {
    // no shortcut needed: the name shown comes from here
    static constexpr wchar_t name[] = L"BArch";
    RegSetKeyValueW(HKEY_CURRENT_USER, LR"(Software\Classes\AppUserModelId\BArch.Control)", L"DisplayName", REG_SZ, name, sizeof name);
}

bool show(const std::string &title, const std::string &body, bool urgent) {
    using namespace winrt::Windows::UI::Notifications;
    try {
        const auto xml = ToastNotificationManager::GetTemplateContent(ToastTemplateType::ToastText02);
        const auto texts = xml.GetElementsByTagName(L"text");
        // as text nodes, never as markup: device names come from the network
        texts.Item(0).AppendChild(xml.CreateTextNode(winrt::to_hstring(title)));
        texts.Item(1).AppendChild(xml.CreateTextNode(winrt::to_hstring(shorten(body))));
        if (urgent) xml.DocumentElement().SetAttribute(L"scenario", L"urgent");
        ToastNotification n(xml);
        if (urgent) n.Priority(ToastNotificationPriority::High);
        ToastNotificationManager::CreateToastNotifier(kApp).Show(n);
        return true;
    } catch (...) {          // notifications off, or text that is not UTF-8: never a reason to die
        return false;
    }
}

}  // namespace toast
