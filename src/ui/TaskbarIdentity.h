#pragma once

#include <windows.h>
#include <propsys.h>

class TaskbarIdentity {
public:
    static void setProcessIdentity();
    explicit TaskbarIdentity(HWND window);
    ~TaskbarIdentity();
    TaskbarIdentity(const TaskbarIdentity&) = delete;
    TaskbarIdentity& operator=(const TaskbarIdentity&) = delete;

    bool configured() const { return applied; }

private:
    IPropertyStore* properties=nullptr;
    bool applied=false;
};
