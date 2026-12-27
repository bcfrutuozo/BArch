// Folder as a QML type: the class itself is in files_core, which the tests use without a window.
#pragma once
#include "folder.h"

#include <QtQml/qqmlregistration.h>

struct FolderQml {
    Q_GADGET
    QML_FOREIGN(files::Folder)
    QML_NAMED_ELEMENT(Folder)
};
