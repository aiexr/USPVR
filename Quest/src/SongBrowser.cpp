#include "SongBrowser.hpp"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <iterator>
#include <map>
#include <sstream>
#include <utility>

namespace vr
{
static std::string upper(std::string text)
{
    for (char& c : text) if (c>='a' && c<='z') c -= 'a'-'A';
    return text;
}

void SongBrowser::Pack::add(const SongInfo& song)
{
    ++charts;
    if (titles.size()<3 && std::find(titles.begin(),titles.end(),song.title)==titles.end())
        titles.push_back(song.title);
}

static constexpr const char* statuses[] = {"All songs","Unplayed","Played","Cleared","Uncleared"};
static constexpr const char* levels[] = {"All levels","Lv 1-5","Lv 6-10","Lv 11-15","Lv 16+"};
static constexpr const char* sorts[] = {"Title","Artist","Level","BPM","Best score","Play count"};

void LibraryPosition::save(std::ostream& out) const
{
    if (chartId.empty()) return;
    out<<"library "<<std::quoted(chartId)<<' '<<row<<' '<<status<<' '<<level<<' '<<sort<<' '
       <<descending<<' '<<favoritesOnly<<' '<<std::quoted(folder)<<' '<<std::quoted(query)<<'\n';
}

void LibraryPosition::load(std::istream& in)
{
    LibraryPosition p;
    if (in>>std::quoted(p.chartId)>>p.row>>p.status>>p.level>>p.sort>>p.descending>>p.favoritesOnly
          >>std::quoted(p.folder)>>std::quoted(p.query) &&
        !p.chartId.empty() && p.row>=0 && p.status>=0 && p.status<int(std::size(statuses)) &&
        p.level>=0 && p.level<int(std::size(levels)) && p.sort>=0 && p.sort<int(std::size(sorts)) &&
        p.query.size()<=48 && p.folder.size()<=512)
        *this=std::move(p);
}

LibraryPosition SongBrowser::position() const
{
    if (matches.empty()) return {};
    const int row=choosingFolder ? savedIndex : index;
    return {matches[row].id,folder,query,row,status,level,sort,descending,favoritesOnly};
}

void SongBrowser::open(std::vector<SongInfo> songs,const LibraryPosition& resume)
{
    typing=choosingFolder=filtering=pinned=false;
    folder=resume.folder;
    query=resume.query;
    status=resume.status;
    level=resume.level;
    sort=resume.sort;
    descending=resume.descending;
    favoritesOnly=resume.favoritesOnly;
    library = std::move(songs);
    sortLibrary();
    folders.clear();
    folders.emplace_back();
    std::map<std::string,Pack> packs;
    for (const auto& song:library)
    {
        if (!resume.chartId.empty() && song.id==resume.chartId) selections[song.favoriteKey()]=song.id;
        folders.front().add(song);
        packs[song.folder].add(song);
    }
    if (!packs.count(folder)) folder.clear();
    for (auto& [name,pack]:packs)
    {
        pack.name=name;
        folders.push_back(std::move(pack));
    }
    refresh();
    // A removed pack or a newly cleared song can empty the saved view.
    if (matches.empty() && !library.empty()) press(Clear);
    if (matches.empty() || resume.chartId.empty()) return;
    const auto it=std::find_if(matches.begin(),matches.end(),[&](const SongInfo& song){
        return song.id==resume.chartId;
    });
    select(it==matches.end() ? std::min(resume.row,count()-1) : int(it-matches.begin()));
}

// Sort once per library or order change. Filtering then stays linear even
// when a player has several thousand charts and types on the VR keyboard.
void SongBrowser::sortLibrary()
{
    auto compare=[](const std::string& a,const std::string& b) {
        auto fold=[](unsigned char c) { return c>='a' && c<='z' ? c-'a'+'A' : int(c); };
        for (size_t i=0;i<std::min(a.size(),b.size());++i)
            if (int diff=fold(a[i])-fold(b[i])) return diff;
        return int(a.size())-int(b.size());
    };
    std::stable_sort(library.begin(),library.end(),[&](const SongInfo& a,const SongInfo& b){
        const auto& l=descending ? b : a;
        const auto& r=descending ? a : b;
        switch (sort)
        {
        case 1: return compare(l.artist,r.artist)<0;
        case 2: return l.level<r.level;
        case 3: return l.bpm<r.bpm;
        case 4: return l.best<r.best;
        case 5: return l.plays<r.plays;
        default:
            if (int order=compare(l.title,r.title)) return order<0;
            return l.level<r.level;
        }
    });
}

void SongBrowser::refresh()
{
    {
        matches.clear();
        charts.clear();
        pinned=false;
        index = 0;
        std::unordered_map<std::string_view,size_t> rows;
        std::istringstream words(query);
        std::vector<std::string> terms;
        for (std::string word; words>>word;) terms.push_back(upper(word));
        for (size_t i=0;i<library.size();++i)
        {
            const auto& song=library[i];
            if (favoritesOnly && !song.favorite) continue;
            if (!folder.empty() && song.folder!=folder) continue;
            if ((status==1 && song.plays) || (status==2 && !song.plays) || (status==3 && !song.clears) ||
                (status==4 && (!song.plays || song.clears))) continue;
            if (level && (song.level <= (level-1)*5 || (level<4 && song.level>level*5))) continue;
            if (!terms.empty())
            {
                const auto text = upper(song.title+" "+song.artist+" "+song.difficulty+" "+song.aliases);
                if (!std::all_of(terms.begin(),terms.end(),[&](const auto& term){return text.find(term)!=std::string::npos;})) continue;
            }
            // Group after filtering so a search for a difficulty opens that chart.
            size_t row=matches.size();
            if (!song.favoriteId.empty()) row=rows.emplace(song.favoriteId,row).first->second;
            if (row==matches.size())
            {
                matches.push_back(song);
                charts.emplace_back();
            }
            else if (auto it=selections.find(song.favoriteId); it!=selections.end() && it->second==song.id)
                matches[row]=song;
            charts[row].push_back(i);
        }
        for (auto& group:charts)
            if (group.size()>1) std::stable_sort(group.begin(),group.end(),[&](size_t a,size_t b){
                return library[a].level<library[b].level;
            });
    }
    top=index/Rows*Rows;
    layout();
}

void SongBrowser::showFolders()
{
    filtering=pinned=false;
    savedIndex=index;
    choosingFolder=true;
    index=0;
    while (index<count()-1 && folders[index].name!=folder) ++index;
    layout();
}

void SongBrowser::closeFolders(bool apply)
{
    choosingFolder=false;
    if (apply && folder!=folders[index].name)
    {
        folder=folders[index].name;
        refresh();
        return;
    }
    index=savedIndex;
    layout();
}

int SongBrowser::chartCount(int row) const
{
    return choosingFolder || matches.empty() ? 0 : int(charts[row].size());
}

int SongBrowser::difficultyKey() const
{
    for (int key=FirstDifficulty;key<FirstDifficulty+Slots;++key)
        if (auto chart=difficulty(key);chart && chart->id==matches[index].id) return key;
    if (chartCount()>Slots) return FirstDifficulty;
    return Continue;
}

const SongInfo* SongBrowser::difficulty(int key) const
{
    const int slot=key-FirstDifficulty, count=chartCount();
    if (slot<0 || slot>=Slots || firstChart+slot>=count || (slot==Slots-1 && count>Slots)) return nullptr;
    return &library[charts[index][firstChart+slot]];
}

void SongBrowser::layoutDifficulties()
{
    if (!localList()) return;
    const int count=chartCount();
    const int slots=std::min(Slots,count);
    if (slots<2) return;
    const float step=1.12f/slots;
    for (int i=0;i<slots;++i)
    {
        const auto* chart=difficulty(FirstDifficulty+i);
        keys[FirstDifficulty+i]={chart ? std::to_string(chart->level) : "More",
            .738f+(i-(slots-1)*.5f)*step,.061f,step-.025f,.159f};
    }
}

void SongBrowser::select(int row)
{
    index=row;
    top=index/Rows*Rows;
    pinned=false;
    firstChart=0;
    if (chartCount()>Slots)
        for (int i=0;i<chartCount();++i)
            if (library[charts[index][i]].id==matches[index].id) firstChart=i-i%(Slots-1);
    layoutDifficulties();
}

void SongBrowser::chooseDifficulty(int key)
{
    if (const auto* song=difficulty(key))
    {
        matches[index]=*song;
        selections[song->favoriteKey()]=song->id;
    }
    else
    {
        firstChart+=Slots-1;
        if (firstChart>=chartCount()) firstChart=0;
        layoutDifficulties();
    }
    pinned=true;
}

void SongBrowser::toggleFilters()
{
    filtering=!filtering;
    pinned=false;
    layout();
}

void SongBrowser::setFavorite(const std::string& id,bool value)
{
    for (auto& song:library) if (song.favoriteKey()==id) song.favorite=value;
    if (!favoritesOnly)
    {
        for (auto& song:matches) if (song.favoriteKey()==id) song.favorite=value;
        return;
    }
    const int oldIndex=index;
    refresh();
    index=std::min(oldIndex,std::max(0,count()-1));
    select(index);
}

void SongBrowser::keyboard(bool visible)
{
    filtering=pinned=false;
    typing=visible;
    layout();
}

std::string SongBrowser::pageLabel() const
{
    if (pages()<=1) return {};
    return "Page "+std::to_string(top/Rows+1)+" / "+std::to_string(pages());
}

int SongBrowser::resultIndex(int key) const
{
    if (key==Result) return typing ? index : top;
    if (!typing && key>=FirstKey && key<Search) return top+1+key-FirstKey;
    return -1;
}

int SongBrowser::resultKey() const
{
    if (!count()) return Clear;
    return typing || index==top ? Result : FirstKey+index-top-1;
}

int SongBrowser::move(int key,int dx,int dy)
{
    if (choosingFolder && dy && resultIndex(key)>=0 && (index-dy<0 || index-dy>=count()))
        return dy>0 || pages()<2 ? Back : Next;
    if (localList())
    {
        if (resultIndex(key)>=0 && dx) return filtering ? Status : chartCount()>1 ? difficultyKey() : Continue;
        if (key>=FirstDifficulty)
        {
            if (dy<0) return Continue;
            if (dy>0) return Star;
            if (dx<0 && key==FirstDifficulty) return resultKey();
        }
        if ((key==Star && dy>0) || (key==Continue && dy<0)) return Filters;
        if (key==Continue && dy>0) return chartCount()>1 ? difficultyKey() : Star;
        if (key==Star && dy<0) return chartCount()>1 ? difficultyKey() : Continue;
        if (!count() && !filtering && key==Clear) return Filters;
        if (dx && (key==Continue || key==Star || (key>=Clear && key<=Direction))) return resultKey();
        if (filtering && key>=Clear && key<=Direction && dy)
        {
            if (key==Clear) return dy>0 ? Direction : Filters;
            if (key==Status && dy>0) return Filters;
            if (key==Direction && dy<0) return Clear;
            return key-dy;
        }
        if (resultIndex(key)>=0 && dy && (index-dy<0 || index-dy>=count()))
            return dy>0 ? Folder : pages()>1 ? Next : Search;
        if ((key==Next || key==Previous) && dy>0) return resultKey();
        if (key>=FirstDifficulty && dx>0 && !enabled(key+1))
            return key<FirstDifficulty+Slots-1 && enabled(FirstDifficulty+Slots-1) ? FirstDifficulty+Slots-1 : resultKey();
        if ((key==Back || (key>=Search && key<=Filters)) && dy<0)
            return filtering && key==Filters ? Status : resultKey();
    }
    if (!typing && dy && resultIndex(key)>=0)
    {
        const int target=index-dy;
        if (target>=0 && target<count())
        {
            select(target);
            return resultKey();
        }
    }
    return neighbor(key,dx,dy);
}

void SongBrowser::layout()
{
    keys = {{"Back",-.76f,.594f,.268f,.112f},{"Clear",.759f,.594f,.27f,.112f},
            {statuses[status],-.69f,.443f,.41f,.113f},{levels[level],-.264f,.443f,.391f,.113f},
            {std::string("Sort   ")+sorts[sort],.228f,.443f,.54f,.113f},
            {descending ? "Descending" : "Ascending",.711f,.443f,.37f,.113f},
            {"<",-.825f,.247f,.14f,.17f},{"",0,.247f,1.46f,.17f},{">",.825f,.247f,.14f,.17f}};
    if (!typing)
    {
        keys.resize(FirstDifficulty+Slots);
        keys[Back]={"Back",-1.178f,.714f,.334f,.158f};
        keys[Folder]={folder.empty() ? "Folders" : folder,-.691f,.714f,.519f,.158f};
        keys[Search]={"Search",-.081f,.714f,.578f,.158f};
        keys[FavoriteFilter]={"Favorites",.491f,.714f,.448f,.158f};
        keys[Filters]={filtering ? "Done" : "Sort & filter",1.06f,.714f,.57f,.158f};
        keys[Previous]={"<",-1.158f,-.693f,.252f,.131f};
        keys[Next]={">",-.256f,-.693f,.252f,.131f};
        for (int i=0;i<Rows;++i)
            keys[i ? FirstKey+i-1 : Result]={"",-.707f,.394f-i*.222f,1.19f,.189f};
        for (int i=Status;i<=Direction;++i)
            keys[i]={keys[i].label,.738f,.265f-(i-Status)*.206f,1.044f,.153f};
        keys[Clear]=filtering ? Key{"Clear filters",.738f,-.651f,1.044f,.155f} : Key{"Clear filters",0,-.22f,.77f,.155f};
        keys[Star]={"Favorite",1.196f,.387f,.16f,.164f};
        keys[Continue]={"Continue",.738f,-.658f,1.065f,.162f};
        select(index);
        return;
    }
    keys[Back].label="Done";
    const char* letters[]={"1234567890","QWERTYUIOP","ASDFGHJKL","ZXCVBNM"};
    const char* marks[]={"!@#$%^&*()","-_=+[]{}|~",":;\"'?,./\\","<>\x60!@#&"};
    for (int row=0;row<4;++row)
    {
        const std::string line = symbols ? marks[row] : letters[row];
        for (int i=0;i<int(line.size());++i)
            keys.push_back({line.substr(i,1),(i-(line.size()-1)*0.5f)*.181f,.034f-row*.152f,.156f,.128f});
    }
    keys.push_back({symbols ? "ABC" : "#+=", -.697f,-.574f,.386f,.126f});
    keys.push_back({"Space",0,-.574f,.962f,.126f});
    keys.push_back({"Delete",.697f,-.574f,.386f,.126f});
}

bool SongBrowser::enabled(int key) const
{
    if (key<0 || key>=int(keys.size())) return false;
    if (localList())
    {
        if (key==Clear) return filtering || matches.empty();
        if (key>=Status && key<=Direction) return filtering;
        if (key>=Star && (filtering || matches.empty())) return false;
        if (key>=FirstDifficulty) return chartCount()>1 && (difficulty(key) ||
            (chartCount()>Slots && key==FirstDifficulty+Slots-1));
    }
    if (choosingFolder && ((key>=Clear && key<=Direction) || key>=Search)) return false;
    if (key==Previous || key==Next) return typing ? count()>1 : pages()>1;
    if (const int row=resultIndex(key);row>=0) return row<count();
    return true;
}

void SongBrowser::press(int key)
{
    if (!enabled(key)) return;
    if (key==Previous || key==Next)
    {
        const int direction=key==Next ? 1 : -1;
        // Search shows a single match. The list arrows turn a full page.
        if (typing) select((index+count()+direction)%count());
        else select(((top/Rows+pages()+direction)%pages())*Rows);
        return;
    }
    if (!typing && key==FavoriteFilter)
    {
        filtering=false;
        favoritesOnly=!favoritesOnly;
        refresh();
        return;
    }
    switch (key)
    {
    case Clear: query.clear(); folder.clear(); favoritesOnly=false; level=status=0; break;
    case Status: status=(status+1)%std::size(statuses); break;
    case Level: level=(level+1)%std::size(levels); break;
    case Sort: sort=(sort+1)%std::size(sorts); break;
    case Direction: descending=!descending; break;
    default:
        if (key<FirstKey) return;
        const auto& label=keys[key].label;
        if (label=="Delete") { if (!query.empty()) query.pop_back(); }
        else if (label=="ABC" || label=="#+=") symbols=!symbols;
        else if (query.size()<48) query+=label=="Space" ? " " : label;
        break;
    }
    if (key==Sort || key==Direction) sortLibrary();
    refresh();
}

// Stay in the current row horizontally. A vertical flick lands on the closest
// key in the adjacent row, skipping the result when there are no matches.
int SongBrowser::neighbor(int key, int dx, int dy) const
{
    const auto& from=keys[key];
    float best=100;
    int next=key;
    for (int i=0;i<int(keys.size());++i)
    {
        if (i==key || !enabled(i)) continue;
        const float x=keys[i].x-from.x, y=keys[i].y-from.y;
        if (dx && y!=0) continue;
        if (dy && y==0) continue;
        float distance=dx*x+dy*y;
        if (distance<=0) distance+=3;
        distance+=dy ? .04f*std::abs(x) : 0;
        if (distance<best) { best=distance; next=i; }
    }
    return next;
}
}
