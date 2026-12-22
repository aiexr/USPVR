#include "SongBrowser.hpp"
#include <algorithm>
#include <cmath>
#include <iterator>
#include <sstream>
#include <utility>

namespace vr
{
static std::string upper(std::string text)
{
    for (char& c : text) if (c>='a' && c<='z') c -= 'a'-'A';
    return text;
}

void SongBrowser::open(std::vector<SongInfo> songs)
{
    typing=false;
    library = std::move(songs);
    sortLibrary();
    refresh();
}

static constexpr const char* statuses[] = {"All songs","Unplayed","Played","Cleared","Uncleared"};
static constexpr const char* levels[] = {"All levels","Lv 1-5","Lv 6-10","Lv 11-15","Lv 16+"};
static constexpr const char* sorts[] = {"Title","Artist","Level","BPM","Best score","Play count"};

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
        index = 0;
        std::istringstream words(query);
        std::vector<std::string> terms;
        for (std::string word; words>>word;) terms.push_back(upper(word));
        for (const auto& song : library)
        {
            if ((status==1 && song.plays) || (status==2 && !song.plays) || (status==3 && !song.clears) ||
                (status==4 && (!song.plays || song.clears))) continue;
            if (level && (song.level <= (level-1)*5 || (level<4 && song.level>level*5))) continue;
            if (!terms.empty())
            {
                const auto text = upper(song.title+" "+song.artist+" "+song.difficulty);
                if (!std::all_of(terms.begin(),terms.end(),[&](const auto& term){return text.find(term)!=std::string::npos;})) continue;
            }
            matches.push_back(song);
        }
    }
    top=std::min(index,std::max(0,int(matches.size())-Rows));
    layout();
}

void SongBrowser::keyboard(bool visible)
{
    typing=visible;
    layout();
}

int SongBrowser::resultIndex(int key) const
{
    if (key==Result) return typing ? index : top;
    if (!typing && key>=FirstKey && key<Search) return top+1+key-FirstKey;
    return -1;
}

int SongBrowser::resultKey() const
{
    if (matches.empty()) return Clear;
    return typing || index==top ? Result : FirstKey+index-top-1;
}

int SongBrowser::move(int key,int dx,int dy)
{
    if (!typing && dy && resultIndex(key)>=0)
    {
        const int target=index-dy;
        if (target>=0 && target<int(matches.size()))
        {
            index=target;
            top=std::clamp(top,index-Rows+1,index);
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
        keys[Back]={"Back",-.761f,.595f,.268f,.112f};
        keys[Clear]={"Clear",.76f,.595f,.27f,.112f};
        keys[Previous]={"<",-.781f,-.568f,.179f,.118f};
        keys[Next]={">",-.329f,-.568f,.179f,.118f};
        for (int i=0;i<Rows;++i)
        {
            Key row{"",.367f,.259f-i*.202f,1.056f,.176f};
            if (!i) keys[Result]=row;
            else keys.push_back(row);
        }
        keys.push_back({"Search",0,.595f,1.18f,.112f});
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
    if (key==Previous || key==Next) return matches.size()>1;
    if (const int row=resultIndex(key);row>=0) return row<int(matches.size());
    return true;
}

void SongBrowser::press(int key)
{
    if (!enabled(key)) return;
    if (key==Previous || key==Next)
    {
        const int count=int(matches.size());
        index=(index+count+(key==Next ? 1 : -1))%count;
        top=std::clamp(top,index-Rows+1,index);
        return;
    }
    switch (key)
    {
    case Clear: query.clear(); level=status=0; break;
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
