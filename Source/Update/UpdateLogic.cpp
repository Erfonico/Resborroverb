#include "UpdateLogic.h"

namespace resb::update
{

static juce::Array<int> toParts (juce::String v)
{
    v = v.trim();
    if (v.startsWithIgnoreCase ("v"))
        v = v.substring (1);

    const int dash = v.indexOfAnyOf ("-+");
    if (dash >= 0)
        v = v.substring (0, dash);

    juce::Array<int> parts;
    for (auto& s : juce::StringArray::fromTokens (v, ".", ""))
        parts.add (s.getIntValue());
    return parts;
}

int compareVersions (const juce::String& a, const juce::String& b)
{
    auto pa = toParts (a), pb = toParts (b);
    const int n = juce::jmax (pa.size(), pb.size());
    for (int i = 0; i < n; ++i)
    {
        const int x = i < pa.size() ? pa[i] : 0;
        const int y = i < pb.size() ? pb[i] : 0;
        if (x != y)
            return x < y ? -1 : 1;
    }
    return 0;
}

juce::String installerSuffixForThisOS()
{
   #if JUCE_MAC
    return ".pkg";
   #elif JUCE_WINDOWS
    return "-windows-setup.exe";
   #else
    return {};
   #endif
}

ReleaseInfo parseRelease (const juce::String& json, const juce::String& installerSuffix)
{
    ReleaseInfo info;
    const auto root = juce::JSON::parse (json);
    if (! root.isObject())
        return info;

    info.version = root.getProperty ("tag_name", {}).toString();
    info.pageUrl = root.getProperty ("html_url", {}).toString();
    if (info.version.isEmpty())
        return info;

    if (info.version.startsWithIgnoreCase ("v"))
        info.version = info.version.substring (1);

    if (auto* assets = root.getProperty ("assets", {}).getArray())
    {
        for (auto& a : *assets)
        {
            const auto name = a.getProperty ("name", {}).toString();
            const auto url = a.getProperty ("browser_download_url", {}).toString();
            if (name == "SHA256SUMS.txt")
                info.sumsUrl = url;
            else if (installerSuffix.isNotEmpty() && name.endsWith (installerSuffix))
            {
                info.installerName = name;
                info.installerUrl = url;
            }
        }
    }

    info.valid = true;
    return info;
}

juce::String findChecksum (const juce::String& sumsText, const juce::String& fileName)
{
    for (auto& line : juce::StringArray::fromLines (sumsText))
    {
        const auto t = line.trim();
        const int sp = t.indexOfAnyOf (" \t");
        if (sp <= 0)
            continue;

        auto name = t.substring (sp).trim();
        if (name.startsWithChar ('*'))
            name = name.substring (1);

        if (name == fileName)
            return t.substring (0, sp).toLowerCase();
    }
    return {};
}

} // namespace resb::update
