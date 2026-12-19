#include "UpdateService.h"
#include <juce_cryptography/juce_cryptography.h>

namespace resb
{

static constexpr juce::int64 checkIntervalMs = 6LL * 60 * 60 * 1000;

UpdateService::UpdateService() : juce::Thread ("Resborroverb update")
{
    snap.release.version = {};
}

UpdateService::~UpdateService()
{
    stopThread (20000);
}

juce::PropertiesFile::Options UpdateService::options() const
{
    juce::PropertiesFile::Options o;
    o.applicationName = "Resborroverb";
    o.filenameSuffix = ".settings";
    o.folderName = "Resborroverb";
    o.osxLibrarySubFolder = "Application Support";
    o.commonToAllUsers = false;
    o.storageFormat = juce::PropertiesFile::storeAsXML;
    return o;
}

juce::PropertiesFile& UpdateService::props()
{
    if (file == nullptr)
        file = std::make_unique<juce::PropertiesFile> (options());
    return *file;
}

UpdateService::Snapshot UpdateService::getSnapshot() const
{
    const juce::ScopedLock sl (lock);
    return snap;
}

bool UpdateService::isAutoCheckEnabled() const
{
    return const_cast<UpdateService*> (this)->props().getBoolValue ("autoCheck", true);
}

void UpdateService::setAutoCheckEnabled (bool b)
{
    props().setValue ("autoCheck", b);
    props().saveIfNeeded();
}

void UpdateService::setState (State s, const juce::String& message)
{
    {
        const juce::ScopedLock sl (lock);
        snap.state = s;
        snap.message = message;
    }
    sendChangeMessage();
}

void UpdateService::checkIfDue()
{
    if (! canInstallInPlace() || ! isAutoCheckEnabled())
        return;

    const auto last = (juce::int64) props().getValue ("lastCheck", "0").getLargeIntValue();
    if (juce::Time::currentTimeMillis() - last >= checkIntervalMs)
        checkNow();
}

void UpdateService::checkNow()
{
    if (task.load() != Task::None || isThreadRunning())
        return;
    task = Task::Check;
    startThread();
}

void UpdateService::downloadAndInstall()
{
    const auto s = getSnapshot();
    if (s.state != State::Available || ! s.release.valid || s.release.installerUrl.isEmpty())
        return;
    if (task.load() != Task::None || isThreadRunning())
        return;
    task = Task::Download;
    startThread();
}

juce::String UpdateService::fetchText (const juce::String& url, int timeoutMs) const
{
    auto opts = juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                    .withConnectionTimeoutMs (timeoutMs)
                    .withNumRedirectsToFollow (5)
                    .withExtraHeaders ("User-Agent: Resborroverb/" RESBORROVERB_VERSION "\r\nAccept: application/vnd.github+json\r\n");

    if (auto in = juce::URL (url).createInputStream (opts))
        return in->readEntireStreamAsString();
    return {};
}

void UpdateService::run()
{
    const auto t = task.load();
    if (t == Task::Check)
        doCheck();
    else if (t == Task::Download)
        doDownload();
    task = Task::None;
}

void UpdateService::doCheck()
{
    setState (State::Checking);

    const auto json = fetchText ("https://api.github.com/repos/" RESBORROVERB_REPO "/releases/latest", 10000);
    auto info = update::parseRelease (json, update::installerSuffixForThisOS());

    if (! info.valid)
    {
        setState (State::Failed, "Could not reach GitHub");
        return;
    }

    props().setValue ("lastCheck", juce::String (juce::Time::currentTimeMillis()));
    props().saveIfNeeded();

    const bool newer = update::compareVersions (info.version, RESBORROVERB_VERSION) > 0;
    {
        const juce::ScopedLock sl (lock);
        snap.release = info;
        snap.latestVersion = info.version;
    }
    setState (newer ? State::Available : State::UpToDate);
}

void UpdateService::doDownload()
{
    const auto rel = getSnapshot().release;
    setState (State::Downloading, "Downloading " + rel.installerName);

    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Resborroverb-update");
    dir.createDirectory();
    auto target = dir.getChildFile (rel.installerName);
    target.deleteFile();

    auto opts = juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                    .withConnectionTimeoutMs (15000)
                    .withNumRedirectsToFollow (5)
                    .withExtraHeaders ("User-Agent: Resborroverb/" RESBORROVERB_VERSION "\r\n");

    auto in = juce::URL (rel.installerUrl).createInputStream (opts);
    if (in == nullptr)
    {
        setState (State::Failed, "Download failed");
        return;
    }

    {
        juce::FileOutputStream out (target);
        if (! out.openedOk())
        {
            setState (State::Failed, "Cannot write to the temp folder");
            return;
        }

        char buffer[64 * 1024];
        while (! threadShouldExit())
        {
            const int got = in->read (buffer, (int) sizeof (buffer));
            if (got < 0) { setState (State::Failed, "Download interrupted"); target.deleteFile(); return; }
            if (got == 0) break;
            out.write (buffer, (size_t) got);
        }
        out.flush();
    }

    if (threadShouldExit())
    {
        target.deleteFile();
        return;
    }

    // verify against the published checksum
    const auto expected = update::findChecksum (fetchText (rel.sumsUrl, 10000), rel.installerName);
    const auto actual = juce::SHA256 (target).toHexString().toLowerCase();

    if (expected.isEmpty() || expected != actual)
    {
        target.deleteFile();
        setState (State::Failed, expected.isEmpty() ? "No checksum published for this file"
                                                    : "Checksum mismatch: file discarded");
        return;
    }

    setState (State::Installing, "Opening installer");
    juce::MessageManager::callAsync ([target]
    {
        target.startAsProcess();
    });
}

} // namespace resb
