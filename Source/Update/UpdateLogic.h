#pragma once

#include <juce_core/juce_core.h>

namespace resb::update
{

struct ReleaseInfo
{
    juce::String version;        // "0.2.0"
    juce::String pageUrl;        // human-readable release page
    juce::String installerName;  // file name of the installer for this OS (empty on Linux)
    juce::String installerUrl;
    juce::String sumsUrl;        // SHA256SUMS.txt
    bool valid = false;
};

/** Compares dotted version strings ("v1.2.0", "1.10"). Returns -1, 0 or 1. */
int compareVersions (const juce::String& a, const juce::String& b);

/** Installer file suffix for the running OS: ".pkg", "-windows-setup.exe", or "" on Linux. */
juce::String installerSuffixForThisOS();

/** Parses the JSON of GitHub's "latest release" endpoint. */
ReleaseInfo parseRelease (const juce::String& json, const juce::String& installerSuffix);

/** Finds the hex digest for a file in a "sha256sum" style listing. Empty if absent. */
juce::String findChecksum (const juce::String& sumsText, const juce::String& fileName);

} // namespace resb::update
