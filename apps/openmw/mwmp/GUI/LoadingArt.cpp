#include "LoadingArt.hpp"

#include <algorithm>
#include <istream>
#include <random>

#include <components/vfs/manager.hpp>

namespace
{
    const std::string sPicturePrefix = "mt/loading";
    const std::string sPictureExtension = ".jpg";
    const std::string sTipsFile = "mt/tips.txt";

    // Not Misc::Rng, so the pictures don't change what the game rolls
    std::mt19937& getRandom()
    {
        static std::mt19937 random{ std::random_device{}() };
        return random;
    }
}

const std::string mwmp::LoadingArt::sLogo = "mt/logo.png";
const double mwmp::LoadingArt::sPictureAspect = 16.0 / 9.0;

mwmp::LoadingArt::LoadingArt(const VFS::Manager* vfs)
{
    std::string prefix = sPicturePrefix;
    vfs->normalizeFilename(prefix);
    const auto& index = vfs->getIndex();
    for (auto it = index.lower_bound(prefix); it != index.end(); ++it)
    {
        const std::string& name = it->first;
        if (name.compare(0, prefix.size(), prefix) != 0)
            break;
        if (name.size() > sPictureExtension.size()
            && name.compare(name.size() - sPictureExtension.size(), std::string::npos, sPictureExtension) == 0)
            mPictures.mCards.push_back(name);
    }

    if (vfs->exists(sTipsFile))
    {
        const Files::IStreamPtr file = vfs->get(sTipsFile);
        std::string line;
        while (std::getline(*file, line))
        {
            if (!line.empty() && line.back() == '\r')
                line.pop_back();
            if (!line.empty())
                mTips.mCards.push_back(line);
        }
    }
}

std::string mwmp::LoadingArt::next(Deck& deck)
{
    if (deck.mCards.empty())
        return std::string();
    if (deck.mNext == 0)
    {
        const std::string last = deck.mCards.back();
        std::shuffle(deck.mCards.begin(), deck.mCards.end(), getRandom());
        if (deck.mCards.front() == last)
            std::swap(deck.mCards.front(), deck.mCards.back());
    }
    const std::string card = deck.mCards[deck.mNext];
    deck.mNext = (deck.mNext + 1) % deck.mCards.size();
    return card;
}
