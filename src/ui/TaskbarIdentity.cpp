#include "TaskbarIdentity.h"
#include <QCoreApplication>
#include <QDir>
#include <propkey.h>
#include <propvarutil.h>
#include <shellapi.h>
#include <shobjidl.h>

namespace {
constexpr wchar_t appId[]=L"NevadaProject.Nevada";

bool setString(IPropertyStore* store, const PROPERTYKEY& key, const std::wstring& text) {
    PROPVARIANT value{};
    if(FAILED(InitPropVariantFromString(text.c_str(),&value))) return false;
    const auto result=store->SetValue(key,value);
    PropVariantClear(&value);
    return SUCCEEDED(result);
}
}

void TaskbarIdentity::setProcessIdentity() {
    SetCurrentProcessExplicitAppUserModelID(appId);
}

TaskbarIdentity::TaskbarIdentity(HWND window) {
    if(FAILED(SHGetPropertyStoreForWindow(window,IID_PPV_ARGS(&properties)))) return;
    const auto exe=QDir::toNativeSeparators(QCoreApplication::applicationFilePath());
    // Set the relaunch properties before publishing the window's identity.
    // The pinned entry should start the editor itself, even when opened from a project.
    applied=setString(properties,PKEY_AppUserModel_RelaunchCommand,('"'+exe+'"').toStdWString()) &&
        setString(properties,PKEY_AppUserModel_RelaunchDisplayNameResource,("@"+exe+",-101").toStdWString()) &&
        setString(properties,PKEY_AppUserModel_RelaunchIconResource,(exe+",-1").toStdWString()) &&
        setString(properties,PKEY_AppUserModel_ID,appId);
}

TaskbarIdentity::~TaskbarIdentity() {
    if(!properties) return;
    const PROPVARIANT empty{};
    for(const auto* key:{&PKEY_AppUserModel_ID,&PKEY_AppUserModel_RelaunchIconResource,
          &PKEY_AppUserModel_RelaunchDisplayNameResource,&PKEY_AppUserModel_RelaunchCommand})
        properties->SetValue(*key,empty);
    properties->Release();
}
