// Manages the current user's sign-in entry for the installed application.
#pragma once
#include <QString>

class StartupManager {
public:
    // Check whether this user has an active startup registration.
    static bool enabled();
    // Register a quoted executable path or remove our own entry.
    static bool setEnabled(bool on);
    // Apply the approved default on first launch and respect later opt-outs.
    static bool initialize();
};
