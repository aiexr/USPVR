#pragma once

#include <iosfwd>
#include <string>
#include <string_view>
#include <unordered_map>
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

struct LibraryPosition
{
    std::string chartId, folder, query;
    int row=0, status=0, level=0, sort=0;
    bool descending=false, favoritesOnly=false;
    void save(std::ostream& out) const;
    void load(std::istream& in);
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
    enum LibraryControl { Folder=Search+1, FavoriteFilter, Filters, Star, Continue, FirstDifficulty };
    static constexpr int Slots=4;
    bool filtering=false, pinned=false;
    bool localList() const { return !typing && !choosingFolder; }
    bool filterActive() const { return status || level || sort || descending; }
    int chartCount(int row) const;
    int chartCount() const { return chartCount(index); }
    int difficultyKey() const;
    const SongInfo* difficulty(int key) const;
    void chooseDifficulty(int key);
    void select(int row);
    void toggleFilters();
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
    int pages() const { return (count()+Rows-1)/Rows; }
    std::string pageLabel() const;
    int count() const { return choosingFolder ? int(folders.size()) : int(matches.size()); }
    void showFolders();
    void closeFolders(bool apply);
    void setFavorite(const std::string& id,bool value);
    void keyboard(bool visible);
    int resultIndex(int key) const;
    int resultKey() const;
    int move(int key,int dx,int dy);
    LibraryPosition position() const;
    void open(std::vector<SongInfo> songs,const LibraryPosition& resume={});
    void press(int key);
    bool enabled(int key) const;
    int neighbor(int key, int dx, int dy) const;

private:
    std::vector<SongInfo> library;
    // Each visible song points at its matching charts in the sorted library.
    std::vector<std::vector<size_t>> charts;
    std::unordered_map<std::string,std::string> selections;
    int firstChart=0;
    void layoutDifficulties();
    int savedIndex=0;
    int status = 0, level = 0, sort = 0;
    bool descending = false, symbols = false;
    void sortLibrary();
    void refresh();
    void layout();
};
}
