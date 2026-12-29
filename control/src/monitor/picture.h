// A real photo of a part, from its maker's own page (agent/hardware_pics.py): fetched once, kept, and never
// asked again unless Bruno replaces it himself. No root, and nothing while nobody opens the Hardware page.
#pragma once
#include <QString>

namespace monitor {

// the cached file for this part, or empty: the maker's page is only asked the first time this exact
// vendor and model are ever seen (kind: cpu, board, gpu, memory, disk)
QString picture(const QString &vendor, const QString &model, const QString &kind);

}  // namespace monitor
