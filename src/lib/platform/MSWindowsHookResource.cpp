#include "MSWindowsHookResource.h"

namespace inputleap {

WindowsHookResource::WindowsHookResource() :
    _hook(nullptr)
{
}

WindowsHookResource::~WindowsHookResource()
{
    unset();
}

bool WindowsHookResource::set(int idHook, HOOKPROC lpfn, HINSTANCE hmod, DWORD dwThreadId)
{
    if (is_set())
        return false;
    _hook = SetWindowsHookEx(idHook, lpfn, hmod, dwThreadId);
    return is_set();
}

bool WindowsHookResource::unset()
{
    if (!is_set())
        return true;
    // this fails when the hook was installed by a thread on another desktop
    // (e.g. the lock screen before waking up), or that thread has exited and
    // the hook is gone. either way it no longer hooks this desktop, so forget
    // it: keeping it would make every later set() fail
    bool ok = UnhookWindowsHookEx(_hook) != 0;
    _hook = nullptr;
    return ok;
}

bool WindowsHookResource::is_set() const { return _hook != nullptr; }
WindowsHookResource::operator HHOOK() const { return _hook; }

} // namespace inputleap
