#pragma once

#include <string>
#include <vector>

namespace vr
{
struct SongInfo
{
    std::string title, artist;
    int level = 0, bpm = 0;
    int plays = 0, clears = 0, best = 0;
    std::string id, levels, difficulty{};
    std::string aliases{}, folder="Included", favoriteId{};
    bool favorite=false;
    const std::string& favoriteKey() const { return favoriteId.empty() ? id : favoriteId; }
};

// The keyboard and pointer use the same key bounds. Rebuild only on input,
// never while drawing a frame or sampling the audio clock.
class SongBrowser
{
public:
    struct Key
    {
        std::string label;
        float x, y, width, height;
    };
    enum Control { Back, Clear, Status, Level, Sort, Direction, Previous, Result, Next, FirstKey };
    std::vector<Key> keys;
    std::string query;
    std::vector<SongInfo> matches;
    int index = 0;
    bool typing = false;
    static constexpr int Rows=5, Search=FirstKey+Rows-1;
    static constexpr int Folder=Search+1, FavoriteFilter=Folder+1, FirstStar=FavoriteFilter+1;
    struct Pack
    {
        std::string name;
        int charts=0;
        std::vector<std::string> titles;
        void add(const SongInfo& song);
    };
    std::vector<Pack> folders;
    std::string folder;
    bool choosingFolder=false, favoritesOnly=false;
    int top=0;
    int count() const { return choosingFolder ? int(folders.size()) : int(matches.size()); }
    void showFolders();
    void closeFolders(bool apply);
    int starIndex(int key) const;
    void setFavorite(const std::string& id,bool value);
    void keyboard(bool visible);
    int resultIndex(int key) const;
    int resultKey() const;
    int move(int key,int dx,int dy);
    void open(std::vector<SongInfo> songs);
    void press(int key);
    bool enabled(int key) const;
    int neighbor(int key, int dx, int dy) const;

private:
    std::vector<SongInfo> library;
    int savedIndex=0, savedTop=0;
    int status = 0, level = 0, sort = 0;
    bool descending = false, symbols = false;
    void sortLibrary();
    void refresh();
    void layout();
};
}
