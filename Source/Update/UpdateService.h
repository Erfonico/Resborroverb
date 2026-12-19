#pragma once

#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>
#include <juce_data_structures/juce_data_structures.h>
#include "UpdateLogic.h"

namespace resb
{

#ifndef RESBORROVERB_VERSION
 #define RESBORROVERB_VERSION "0.0.0"
#endif
#ifndef RESBORROVERB_REPO
 #define RESBORROVERB_REPO "Erfonico/Resborroverb"
#endif

/** Checks GitHub releases for a newer version, and on macOS and Windows downloads the
    installer, verifies its SHA-256 against the published SHA256SUMS.txt and opens it. */
class UpdateService : private juce::Thread,
                      public juce::ChangeBroadcaster
{
public:
    enum class State { Idle, Checking, UpToDate, Available, Downloading, Installing, Failed };

    struct Snapshot
    {
        State state = State::Idle;
        juce::String latestVersion;
        juce::String message;
        update::ReleaseInfo release;
    };

    UpdateService();
    ~UpdateService() override;

    static juce::String currentVersion() { return RESBORROVERB_VERSION; }
    static juce::String releasesPageUrl() { return "https://github.com/" RESBORROVERB_REPO "/releases"; }
    static bool canInstallInPlace() { return update::installerSuffixForThisOS().isNotEmpty(); }

    Snapshot getSnapshot() const;

    bool isAutoCheckEnabled() const;
    void setAutoCheckEnabled (bool);

    /** Checks if enabled and at least 6 hours have passed. Never runs on Linux. */
    void checkIfDue();
    void checkNow();
    void downloadAndInstall();

private:
    enum class Task { None, Check, Download };

    void run() override;
    void doCheck();
    void doDownload();
    void setState (State, const juce::String& message = {});
    juce::String fetchText (const juce::String& url, int timeoutMs) const;

    juce::PropertiesFile::Options options() const;
    juce::PropertiesFile& props();

    mutable juce::CriticalSection lock;
    Snapshot snap;
    std::atomic<Task> task { Task::None };
    std::unique_ptr<juce::PropertiesFile> file;
};

} // namespace resb
