//
// Created by ssj5v on 22-01-2025.
//

#ifndef QUITEDITOR_H
#define QUITEDITOR_H
#include <limits>
#include "editor/window/menubar/menubaritem.h"


class MQuitEditorMenubarItem : public MMenubarItem {
    DEFINE_OBJECT_SUBCLASS(MQuitEditorMenubarItem)
public:
    // Always the last item in File, whatever else is added there (windows
    // registered under File/ get priorities in the thousands).
    [[nodiscard]] int getPriority() const override { return std::numeric_limits<int>::max(); };
    [[nodiscard]] SString getPath() const override;
    void onSelect() override;
private:
    static bool registered;
};



#endif //QUITEDITOR_H
