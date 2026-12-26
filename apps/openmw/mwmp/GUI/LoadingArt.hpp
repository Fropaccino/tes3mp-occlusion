#ifndef OPENMW_MWMP_LOADINGART_HPP
#define OPENMW_MWMP_LOADINGART_HPP

#include <string>
#include <vector>

namespace VFS
{
    class Manager;
}

namespace mwmp
{
    /// The server's own pictures and tips for the loading screen, from the folder "mt" of the game's resources:
    /// "loading*.jpg", all 16:9, and "tips.txt" with one tip per line. Both come in a random order, and nothing
    /// comes back before the rest has been shown.
    class LoadingArt
    {
    public:
        static const std::string sLogo;         // for the menu, 4 times as wide as high
        static const double sPictureAspect;

        explicit LoadingArt(const VFS::Manager* vfs);

        bool hasPictures() const { return !mPictures.mCards.empty(); }

        /// Empty if there are none
        std::string nextPicture() { return next(mPictures); }
        std::string nextTip() { return next(mTips); }

    private:
        struct Deck
        {
            std::vector<std::string> mCards;
            size_t mNext = 0;
        };

        static std::string next(Deck& deck);

        Deck mPictures;
        Deck mTips;
    };
}

#endif
