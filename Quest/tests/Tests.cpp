#include "Game.hpp"
#include "Scene.hpp"
#include "Effects.hpp"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <iterator>
#include <sstream>
#include <stdexcept>

using namespace vr;

static void require(bool success, const char* test)
{
    if (!success) throw std::runtime_error(test);
}

static Input rest()
{
    Input i;
    i.tracked = {true,true};
    i.positioned = i.aimPositioned = {true,true};
    i.hands = {Point{-0.22f,-0.25f,-0.42f},Point{0.22f,-0.25f,-0.42f}};
    return i;
}

static void step(Game& game, int direction = 0, bool back = false)
{
    auto in = rest();
    game.update(in,0);
    in.scroll = direction;
    in.down[Input::A] = !direction && !back;
    in.back = back;
    game.update(in,0);
}

static void aim(Game& game, int row, float x = 0.15f)
{
    Input in = rest();
    in.pointing = true;
    in.cursor = {x,game.rowY(row),PanelZ};
    game.update(in,0);
    in.down[Input::RightTrigger] = true;
    game.update(in,0);
}

static void stickNavigation(int hz)
{
    Game game(Chart{});
    Input in = rest();
    in.frameSeconds = 1.f/hz;
    auto move = [&](float y, float x = 0) {
        in.scroll = y;
        in.horizontal = x;
        game.update(in,0);
    };
    move(0);
    move(-0.64f);
    require(game.selected == 0,"subthreshold stick cannot move focus");
    for (float y : {-0.7f,-0.62f,-0.72f,-0.46f,-0.9f}) move(y);
    require(game.selected == Game::GetSongsRow,"threshold noise counts as one flick");
    move(1);
    require(game.selected == 0,"vertical reversal is immediate without a neutral frame");
    move(1);
    move(-1);
    require(game.selected == Game::GetSongsRow,"rapid reversal resets the repeat delay");
    in.pointing = true;
    in.cursor = {game.rowX(),game.rowY(0),PanelZ};
    int steps = 0;
    for (int frame = 1; frame <= hz; ++frame)
    {
        const int before = game.selected;
        move(-1);
        if (before == game.selected) continue;
        constexpr int next[]={5,2,3,4,0,1};
        require(game.selected == next[before],"each repeat wraps by one despite pointer motion");
        const float elapsed = frame/float(hz);
        require(std::abs(elapsed-(0.38f+steps*0.13f)) <= 1.01f/hz,"time-based hold delay and cadence");
        ++steps;
    }
    require(steps == 5 && game.selected == 0,"one second hold is refresh-rate independent");
    move(0);
    move(-1);
    move(0);
    move(-1);
    move(0);
    move(-1);
    in.down[Input::A] = true;
    in.frameSeconds = 1.f;
    move(-1);
    require(game.page == Page::Settings && game.selected == 0,"confirm takes precedence over a due repeat");
    in.down[Input::A] = false;
    in.frameSeconds = 1.f/hz;
    for (int i = 0; i < hz; ++i) move(-1);
    require(game.selected == 0,"held stick cannot scroll into the next page");
    in.pointing = false;
    move(0);
    const int speed = game.settings.speed;
    const int range = game.settings.range;
    move(-0.76f,0.67f);
    move(-0.67f,0.76f);
    move(-0.2f,0.9f);
    for (int i = 0; i < hz; ++i) move(0,1);
    require(game.selected == 1 && game.settings.speed == speed && game.settings.range == range,
            "rolling vertical navigation into a horizontal hold cannot edit the new row");
    move(0.8f,0.5f);
    require(game.selected == 0,"vertical reversal still works with the other axis deflected");
    move(0);
    move(-0.45f,0.85f);
    move(-0.85f,0.2f);
    for (int i = 0; i < hz; ++i) move(-1);
    require(game.selected == 0 && game.settings.speed == speed+10,
            "a horizontal edit after release cannot become vertical scrolling");
    move(-0.5f,-0.8f);
    require(game.selected == 0 && game.settings.speed == speed,
            "horizontal reversal still works with the other axis deflected");
    move(0);
    move(-1);
    require(game.selected == 1,"centering unlocks deliberate navigation after an edit");
    move(0);
    for (int i = 0; i < hz; ++i) move(0,1);
    require(game.settings.range == range+5,"holding sideways changes a setting only once");
    move(0,-1);
    require(game.settings.range == range,"direct horizontal reversal adjusts once");
    move(0);
    move(-1);
    in.frameSeconds = 2;
    move(-1);
    in.frameSeconds = 1.f/hz;
    move(-1);
    require(game.selected == 2 || game.selected == 3,"a stall cannot queue a burst of steps");
    move(0);
    step(game,0,true);
    require(game.page == Page::Home && game.selected == 2,"B restores Settings focus");
    step(game,1);
    step(game);
    step(game,0,true);
    aim(game,2);
    require(game.page == Page::Home && game.selected == 1,"leaving tutorial restores focus");
    move(-1);
    require(game.selected == 2,"a fresh flick on B release moves immediately on the parent menu");
    step(game);
    move(-1);
    require(game.page == Page::Settings && game.selected == 1,
            "a fresh flick on A release moves immediately in the submenu");
    step(game);
    move(0,-1);
    require(game.selected == 1 && game.settings.range == range,
            "a fresh sideways flick on A release edits the same setting once");
    game.suspend();
    for (int i = 0; i < hz; ++i) move(-1);
    require(game.selected == 1,"resuming focus ignores stale stick input until centered");
    move(0);
    move(-1);
    require(game.selected == 2,"navigation resumes after centering");
}

static void menuFeedback(int hz)
{
    Game game(Chart{});
    Scene scene;
    scene.advance.fill(36);
    Input in = rest();
    in.frameSeconds = 1.f/hz;
    auto advance = [&](int frames) {
        for (int i = 0; i < frames; ++i) game.update(in,0);
    };
    // Inspect the rendered row backgrounds, not the animation clock. The
    // chevron and text must always belong to the current selection.
    auto draw = [&](int row) {
        scene.draw(game);
        unsigned color = 0;
        int highlights = 0;
        for (size_t i = 0; i < scene.vertices.size(); i += 6)
        {
            const auto& a = scene.vertices[i];
            const auto& b = scene.vertices[i+2];
            // Exclude the shallow bevels on either side of the solid center.
            if (a.u >= 0 || a.position.z != PanelZ || a.position.y-b.position.y < 0.05f ||
                std::abs(b.position.x-a.position.x-game.rowWidth(row)) > 0.00001f ||
                a.r < 128 || a.g < 128) continue;
            ++highlights;
            require(std::abs((a.position.y+b.position.y)/2-game.rowY(row)) < 0.00001f,
                    "highlight follows the latest selection without trailing rows");
            color = (a.r << 16) | (a.g << 8) | a.b;
        }
        require(highlights == 1,"one high contrast menu selection");
        return color;
    };
    advance(hz/3);
    const auto settled = draw(0);
    in.scroll = -1;
    advance(1);
    const auto focused = draw(Game::GetSongsRow);
    require(focused != settled && draw(Game::GetSongsRow) == focused,"immediate focus is stable across repeated draws");
    in.scroll = 1;
    advance(1);
    draw(0);
    in.scroll = 0;
    in.pointing = true;
    in.cursor = {game.rowX(),game.rowY(2),PanelZ};
    advance(1);
    require(draw(2) == focused,"pointer takes focus during a rapid reversal");
    std::vector<Point> glyphs;
    for (const auto& v : scene.vertices) if (v.u >= 0) glyphs.push_back(v.position);
    advance(hz/14);
    const auto halfway = draw(2);
    require(halfway != focused && halfway != settled,"focus eases over multiple frames");
    advance(hz/3);
    require(draw(2) == settled,"stationary hover settles without pulsing");
    size_t glyph = 0;
    for (const auto& v : scene.vertices)
    {
        if (v.u < 0) continue;
        const auto p = glyphs.at(glyph++);
        require(p.x == v.position.x && p.y == v.position.y && p.z == v.position.z,
                "menu text stays fixed in both axes and depth");
    }
    require(glyph == glyphs.size(),"all menu glyphs remain visible");

    in.down[Input::RightTrigger] = true;
    advance(1);
    require(game.page == Page::Settings && draw(0) == focused,"page activation shows destination immediately");
    in = rest();
    in.frameSeconds = 1.f/hz;
    advance(1);
    const int speed = game.settings.speed;
    in.down[Input::A] = true;
    advance(1);
    const auto confirmed = draw(0);
    require(confirmed != focused && confirmed != settled && game.settings.speed == speed+10,
            "A confirms an edit before the focus animation finishes");
    advance(hz/3);
    require(draw(0) == settled && game.settings.speed == speed+10,"held A cannot repeat feedback or edit");
    in.down[Input::A] = false;
    in.pointing = true;
    in.cursor = {0,game.rowY(1),PanelZ};
    advance(1);
    in.down[Input::RightTrigger] = true;
    advance(1);
    require(draw(1) == confirmed,"trigger acknowledges the clicked row immediately");
    in.down[Input::RightTrigger] = false;
    in.scroll = -1;
    advance(1);
    require(draw(2) == focused,"new selection cancels the old confirmation");
}

static int asciiGlyph(const Vertex& v)
{
    int x=int(v.u*Scene::AtlasSize)/96, y=int(v.v*Scene::AtlasSize)/96;
    return 32+x+16*(y%6);
}

// Recover visible glyphs from the atlas, ignoring spaces (no geometry).
static std::string drawText(Scene& scene, const Game& game)
{
    scene.draw(game);
    std::string text;
    for (size_t i = 0; i < scene.vertices.size(); i += 6)
    {
        const auto& v = scene.vertices[i];
        if (v.u >= 0 && (v.r || v.g || v.b)) text += char(asciiGlyph(v));
    }
    return text;
}

static void menuComfortTests(const Chart& chart)
{
    Game game(chart);
    game.settings.arcade = false;
    game.settings.best = 456;
    game.settings.assist = 80;
    game.settings.offsetMs = -40;
    game.settings.mode = Mode::Point;
    Scene scene;
    scene.advance.fill(36);
    // Aim an angled ray from a displaced controller at a panel-local point.
    auto point = [&](float x, float y) {
        const auto& layout = game.menuLayout();
        const Point origin{0.23f,-0.17f,-0.41f};
        const float dx = x*layout.scale()-origin.x, dy = y*layout.scale()-origin.y;
        const float dz = layout.z()-origin.z;
        const float w = std::sqrt(dx*dx+dy*dy+dz*dz)-dz;
        const float norm = std::sqrt(dx*dx+dy*dy+w*w);
        Input in = rest();
        in.grips[1] = {dy/norm,-dx/norm,0,w/norm};
        in.setAim(1,origin,layout);
        return in;
    };
    auto click = [&](int row, float x = 0.42f) {
        auto in = point(x,game.rowY(row));
        game.update(in,0);
        in.down[Input::RightTrigger] = true;
        game.update(in,0);
    };
    auto flick = [&](int direction) {
        Input in = rest();
        game.update(in,0);
        in.horizontal = direction;
        game.update(in,0);
        game.update(in,0);
    };
    click(2);
    click(5);
    require(game.page == Page::Comfort,"Settings opens live menu preview");
    click(0,-0.42f);
    require(game.menuLayout().distanceCm == 155 && game.settings.menu.distanceCm == 165,
            "pointer minus previews one step without committing");
    for (int i=0; i<5; ++i) flick(-1);
    step(game,-1);
    for (int i=0; i<5; ++i) flick(1);
    require(game.menuLayout().distanceCm == 145 && game.menuLayout().scalePercent == 110,
            "distance and size stop at the near and large limits");
    const auto text = drawText(scene,game);
    require(text.find("145cm") != std::string::npos && text.find("110%") != std::string::npos,
            "live preview shows both adjusted values");
    click(3);
    require(game.page == Page::Settings && game.selected == 5,"Save restores Settings focus");
    std::stringstream stored;
    game.settings.save(stored);
    Settings loaded;
    loaded.load(stored);
    require(loaded.menu.distanceCm == 145 && loaded.menu.scalePercent == 110 &&
            loaded.assist == 80 && loaded.offsetMs == -40 && loaded.mode == Mode::Point && loaded.best == game.settings.best,
            "saved layout restores with calibration, mode and best scores");
    click(5);
    click(2);
    require(game.menuLayout().z() == PanelZ && game.menuLayout().scale() == 1,"reset previews original panel");
    step(game,0,true);
    require(game.menuLayout().distanceCm == 145 && game.menuLayout().scalePercent == 110,"B cancels reset");
    click(5);
    for (int i=0; i<8; ++i) click(0);
    for (int i=0; i<6; ++i) click(1,-0.42f);
    require(game.menuLayout().distanceCm == 195 && game.menuLayout().scalePercent == 90,
            "pointer adjustments stop at far and small limits");
    click(4);
    require(game.menuLayout().distanceCm == 145 && game.menuLayout().scalePercent == 110,"Cancel discards both edits");
    click(5);
    click(2);
    game.suspend();
    require(game.page == Page::Settings && game.menuLayout().distanceCm == 145,"focus loss abandons preview");
    click(5);
    click(2);
    click(3);
    require(game.settings.menu.z() == PanelZ && game.settings.menu.scale() == 1,"Save commits reset");
    for (const char* data : {"30 2 40 100 200 90 4", "30 2 40 100 200 90 4 195", "30 2 40 100 200 90 4 0 900"})
    {
        std::istringstream legacy(data);
        loaded.load(legacy);
        require(loaded.menu.z() == PanelZ && loaded.menu.scale() == 1 && loaded.mode == Mode::Knob &&
                loaded.offsetMs == 40 && loaded.best == 0,"retain old preferences without importing scores from another song");
    }

    for (int cm : {145,165,195}) for (int percent : {90,100,110})
    {
        game.settings.menu = {cm,percent};
        click(9);
        require(game.page == Page::Home,"scaled Settings Back remains clickable");
        const float scale = percent/100.f, depth = cm/100.f;
        const float x = game.rowX()+game.rowWidth()/2-0.002f;
        const float y = game.rowY(2);
        auto in = point(x,y);
        game.update(in,0);
        game.update(in,0);
        require(game.selected == 2 && std::abs(game.input.cursor.x-x)<0.00001f &&
                std::abs(game.input.cursor.y-y)<0.00001f,"off-axis ray hits the visible right edge");
        scene.draw(game);
        bool logoSeen = false, rowSeen = false;
        for (const auto& v : scene.vertices)
        {
            const auto p = v.position;
            if (v.u >= 0) require(p.z == -depth,"glyphs share the menu plane");
            if (p.z != -depth) continue;
            logoSeen |= p.x < -0.58f*scale && p.y > 0.1f*scale;
            rowSeen |= std::abs(p.x-(x+0.002f)*scale)<0.00001f && std::abs(p.y-y*scale)<game.rowHalfHeight(2)*scale;
            // Both eyes, 70 mm IPD, a small lean and an 80 x 70 degree view.
            for (float eye : {-0.035f,0.035f})
                require(std::abs(p.x-eye-0.07f)<(depth-0.08f)*0.8391f &&
                        std::abs(p.y+0.06f)<(depth-0.08f)*0.7002f,"menu within both eye frusta");
        }
        require(logoSeen && rowSeen,"logo and row geometry follow the saved layout");
        auto miss = point(x+0.01f,y);
        miss.down[Input::RightTrigger] = true;
        game.update(miss,0);
        require(game.page == Page::Home,"click outside scaled row is ignored");
        click(2);
    }
}

static void menuSounds(const Chart& chart)
{
    Game game(chart);
    step(game);
    require(game.cue == MenuCue::Select,"open chart list");
    game.update(game.input,0);
    require(game.cue == MenuCue::None,"held confirm does not repeat");
    step(game,-1);
    require(game.cue == MenuCue::Move,"new selection plays one tick");
    step(game,0,true);
    require(game.cue == MenuCue::Back,"return plays descending cue");

    MenuSounds sounds;
    std::array<float,512> out;
    for (auto cue : {MenuCue::Move,MenuCue::Select,MenuCue::Change,MenuCue::Back,MenuCue::Complete})
    {
        float peak = 0;
        for (int block = 0; block < 100; ++block)
        {
            sounds.render(out.data(),256,block == 0 ? cue : MenuCue::None);
            for (size_t i = 0; i < out.size(); i += 2)
            {
                require(out[i] == out[i+1] && std::abs(out[i]) < 0.5f,"menu samples within range");
                peak = std::max(peak,std::abs(out[i]));
            }
        }
        require(peak > 0.01f && out.back() == 0,"menu cue sounds and decays to silence");
    }
}

static void searchAndFeedback(const Chart& chart)
{
    Game game(chart);
    game.settings.mode=Mode::Wrist;
    step(game);
    step(game,1);
    require(game.selected==Game::SearchRow,"up from Play focuses search");
    step(game);
    auto& b=game.browser;
    require(game.page==Page::Browser && b.matches.size()==1 && b.matches[0].title=="Elise" &&
            b.matches[0].level==4 && b.matches[0].bpm==120,"browser reads KSH metadata");
    auto click=[&](int key){aim(game,key,game.rowX(key));};
    auto type=[&](std::string label) {
        const auto it=std::find_if(b.keys.begin(),b.keys.end(),[&](const auto& k){ return k.label==label; });
        require(it!=b.keys.end(),"keyboard character available");
        click(int(it-b.keys.begin()));
    };
    type("B");
    require(game.pulse[1]>0 && !game.pulse[0],"keyboard click on trigger hand");
    const auto held=game.input;
    game.update(held,0);
    require(!game.pulse[1] && b.query=="B","held trigger types once without repeat vibration");
    type("E"); type("E"); type("Space"); type("L"); type("I");
    require(b.matches.size()==1,"partial terms match title and artist in either order");
    type("9");
    require(b.matches.empty() && !game.enabled(SongBrowser::Result),"no unrelated result for an empty search");
    type("Delete");
    require(b.matches.size()==1,"delete restores result");
    type("#+="); type("/"); type("ABC");
    require(b.query=="BEE LI/","symbols append to the same query");
    click(SongBrowser::Clear);
    click(SongBrowser::Level);
    click(SongBrowser::Status);
    require(b.matches.size()==1 && b.query.empty(),"unplayed level four");
    click(SongBrowser::Status);
    require(b.matches.empty(),"played filter excludes unplayed songs");
    click(SongBrowser::Clear);
    click(SongBrowser::Result);
    require(game.page==Page::Ready && game.selected==Game::PlayRow,"choosing a result returns to chart setup");
    step(game);
    for (const auto& note:chart.notes)
    {
        if (note.start>=8.f) break;
        const int hand = note.lane<4 ? note.lane/2 : note.lane-4;
        auto in=rest();
        in.down[note.lane]=true;
        game.update(in,note.start);
        require(game.pulse[hand]>0 && game.pulse[1-hand]==0,"BT and FX hits pulse only the playing hand");
        game.update(in,note.start+.01f);
        require(!game.pulse[0] && !game.pulse[1],"held note does not repeat the hit pulse");
        game.update(rest(),note.start+.03f);
    }
    game.update(rest(),9.4f);
    require(!game.pulse[0] && !game.pulse[1],"misses stay silent");
    auto hold=rest();
    hold.down[Input::LeftGrip]=true;
    game.update(hold,10.f);
    require(game.pulse[0]>0 && !game.pulse[1],"hold onset pulses the correct hand");
    for (int frame=1;frame<72;++frame)
    {
        game.update(hold,10.f+frame/72.f);
        require(!game.pulse[0] && !game.pulse[1],"continuous scoring ticks do not buzz");
    }
    auto center=rest();
    center.center=Input::LeftStick;
    game.update(center,11.f);
    require(game.pulse[0] && game.pulse[1],"center signals both controllers");
    game.suspend();
    require(!game.pulse[0] && !game.pulse[1],"no haptic replay across suspension");

    SongBrowser list;
    list.open({{"Zulu","alpha",4,160,3,0,8100000},{"alpha","Beta",12,125,5,4,9100000},{"B","Z",18,110}});
    require(list.matches.front().title=="alpha","case insensitive title order");
    list.toggleFilters();
    list.press(SongBrowser::Sort);
    require(list.matches.front().title=="Zulu","artist order");
    list.press(SongBrowser::Direction);
    require(list.matches.front().title=="B","reverse order");
    require(!list.enabled(SongBrowser::Previous) && list.pageLabel().empty(),"single page hides navigation");
    SongBrowser pages;
    pages.open(std::vector<SongInfo>(12));
    pages.select(3);
    pages.press(SongBrowser::Next);
    require(pages.top==5 && pages.index==5 && pages.pageLabel()=="Page 2 / 3","advance the entire list");
    pages.press(SongBrowser::Next);
    require(pages.top==10 && !pages.enabled(SongBrowser::FirstKey+1),"partial last page");
    pages.move(pages.resultKey(),0,1);
    require(pages.top==5 && pages.index==9,"stick moves one row across pages");
    pages.press(SongBrowser::Previous);
    pages.press(SongBrowser::Previous);
    require(pages.top==10 && pages.index==10,"wrap back to last page");
    pages.keyboard(true);
    pages.press(SongBrowser::Next);
    require(pages.index==11,"keyboard advances one search result");
    list.press(SongBrowser::Sort);
    require(list.index==0 && list.matches[0].level==18,"level sort resets paging");
    list.press(SongBrowser::Sort);
    require(list.matches.front().bpm==160,"BPM order");
    list.press(SongBrowser::Sort);
    require(list.matches.front().best==9100000,"best score order");
    list.press(SongBrowser::Sort);
    require(list.matches.front().plays==5,"play count order");

    SongBrowser packs;
    packs.open({{"Track","Artist",15,150,0,0,0,"hard","","extended"},
                {"track","Artist",4,150,0,0,0,"easy","","light"}});
    require(packs.matches.front().id=="easy","same title sorts by level");
    packs.keyboard(true);
    for (char letter:std::string("EXT"))
        for (int i=SongBrowser::FirstKey;i<int(packs.keys.size());++i)
            if (packs.keys[i].label==std::string(1,letter)) { packs.press(i); break; }
    require(packs.matches.size()==1 && packs.matches[0].id=="hard","search by KSH difficulty");
    list.press(SongBrowser::Status);
    list.press(SongBrowser::Level);
    require(list.matches.empty(),"filters combine");
}

static void songSelect(const Chart& chart)
{
    Game game(chart);
    step(game);
    require(game.page == Page::Ready && game.selected == 0,"Play opens the chart directly");
    Scene scene;
    scene.advance.fill(36);
    require(drawText(scene,game).find("BEST") != std::string::npos,"song select shows local best");
    auto in = rest();
    game.update(in,0);
    in.rightScroll = -1;
    game.update(in,0);
    require(game.selected == Game::FirstLaser,"right stick moves to laser mode");
    for (int i=0;i<ModeCount;++i)
    {
        if (i) step(game,-1);
        step(game);
        require(game.settings.mode==Mode(i) && game.selected==Game::FirstLaser+i,"A selects the focused laser style");
    }
    step(game,0,true);
    require(game.page == Page::Home,"song select returns home");
}

static void speedMenu(const Chart& chart)
{
    Game game(chart);
    step(game);
    step(game);
    auto press = rest();
    press.menu = true;
    game.update(rest(),1.75f);
    game.update(press,1.76f);
    require(game.page == Page::Paused && !game.usesAudio(),"left Menu opens pause");
    aim(game,3);
    require(game.page == Page::Speed,"note speed opens from pause");
    game.update(press,30.f);
    Scene scene;
    scene.advance.fill(36);
    require(drawText(scene,game).find("SetforthischartSetforallcharts") != std::string::npos,"both speed scopes visible");
    aim(game,0,0.72f);
    require(game.previewSpeed==410 && game.noteSpeed()==400 && game.ahead()<1.65f &&
            game.time==1.75f && game.score.miss==0,"speed preview leaves gameplay frozen");
    aim(game,1);
    require(game.page==Page::Paused,"save returns to pause");
    step(game);
    require(game.page==Page::Playing && game.customSpeed() && game.noteSpeed()==410 &&
            game.settings.speed==400,"save only this chart");
    std::stringstream prefs;
    game.saveSettings(prefs);
    Game loaded(chart);
    loaded.loadSettings(prefs);
    require(loaded.noteSpeed()==410 && loaded.customSpeed(),"chart override saved");
    loaded.chart.id = "another";
    require(!loaded.customSpeed() && loaded.noteSpeed()==400,"different chart inherits default");
    game.update(press,1.77f);
    aim(game,3);
    aim(game,0,0.72f);
    step(game,0,true);
    require(game.page==Page::Paused && game.noteSpeed()==410,"cancel discards preview");
    step(game);
    game.update(rest(),1.8f);
    game.update(press,1.81f);
    aim(game,3);
    aim(game,0,0.72f);
    aim(game,2);
    step(game);
    require(!game.customSpeed() && game.noteSpeed()==420 && game.settings.speed==420,"set for all charts");
    auto hit = rest();
    hit.down[0] = true;
    game.update(hit,2.f);
    require(game.score.super==1 && game.score.combo==1,"resume without losing timing");
}

static void menuFocus(const Chart& chart)
{
    Game game(chart);
    aim(game,2);
    Input press = rest();
    press.pointing = true;
    press.cursor = {0,game.rowY(0),PanelZ};
    game.update(press,0);
    const int speed = game.settings.speed;
    press.down[Input::RightTrigger] = true;
    game.update(press,0);
    press.down[Input::A] = true;
    game.update(press,0);
    require(game.settings.speed == speed+10,"overlapping trigger and A commit once");
    aim(game,9);
    require(game.page == Page::Home && game.selected == 2,"pointer Back restores Settings focus");
    aim(game,0);
    aim(game,0,game.rowX(0));
    require(game.page == Page::Playing,"start from song select");
    game.suspend();
    aim(game,2);
    require(game.page == Page::Ready,"pause returns to song select");
}

static Rotation roll(float degrees)
{
    float angle = degrees * 3.14159265f / 360;
    return {0,0,-std::sin(angle),std::cos(angle)};
}

static Rotation yaw(float degrees)
{
    const float angle = degrees*3.14159265f/360;
    return {0,-std::sin(angle),0,std::cos(angle)};
}

static void playableTutorial(const Chart& chart)
{
    Game game(chart);
    game.settings.mode = Mode::Arc;
    game.settings.best = 222;
    aim(game,1);
    require(game.tutorial && game.page == Page::Playing && game.usesAudio(),"tutorial launches a chart");
    Scene scene;
    scene.advance.fill(36);
    const auto& map = game.activeChart();
    require(map.notes.size() == 12 && map.sweeps.size() >= 20,"tutorial has button and laser patterns");
    int lessons = 0;
    for (int frame = 0; frame <= 50*90; ++frame)
    {
        auto in = rest();
        in.frameSeconds = 1.f/90;
        const float t = frame/90.f;
        for (const auto& n : map.notes)
            if (t >= n.start && t < std::max(n.start+0.08f,n.end)) in.down[n.lane] = true;
        for (const auto& s : map.sweeps)
        {
            if (t < s.start || t > s.end) continue;
            const float x = s.at(t);
            in.grips[s.hand] = game.trackingSettings().mode == Mode::Knob ? yaw(x*30) : roll(x*30);
            in.aim[s.hand] = {x*LaneRadius,StrikeY,StrikeZ};
            in.hands[s.hand].x += x*reach;
            in.hands[s.hand].y += heightAt(x);
        }
        game.update(in,t);
        if (frame == 8*90)
            require(game.hits[0].time == t && game.hits[3].time == t,"chord hits appear in both lanes");
        if (frame >= 18*90 && frame < 48*90 && frame%(6*90) == 0)
        {
            require(int(game.trackingSettings().mode) == lessons && game.settings.mode == Mode::Arc &&
                    drawText(scene,game).find(ModeNames[lessons]) != std::string::npos,"gesture caption precedes pattern");
            ++lessons;
        }
    }
    require(lessons == 5 && game.score.perfect > 12 && game.page == Page::Home && game.selected == 1 &&
            !game.tutorial && game.settings.best == 222 && game.scores.empty(),
            "tutorial ends without entering a record or saving a mode");
}

static void localScores(const Chart& chart)
{
    Game game(chart);
    game.settings.best = 12000;
    step(game);
    step(game);
    auto menu = rest();
    menu.menu = true;
    game.update(menu,0.1f);
    aim(game,3);
    aim(game,0,0.72f);
    aim(game,1);
    step(game);
    auto in = rest();
    in.down[0] = true;
    game.update(in,1.f);
    require(game.hits[0].rating == Rating::None && game.keyTravel[0]==1,
            "idle press lights its lane without a hit judgment");
    game.update(rest(),1.8f);
    game.update(in,1.98f);
    require(game.hits[0].rating == Rating::Super && game.hits[0].noteTime == 2.f &&
            game.hits[1].rating == Rating::None,"early hit consumes the matching chip on the correct lane");
    for (int i = 200; i <= 5000; ++i) game.update(rest(),i/100.f);
    require(game.scores.size() == 1 && game.previousBest == 12000,
            "one record per completed chart");
    std::stringstream store;
    store << "malformed record\n";
    game.scores[0].write(store);
    Game loaded(chart);
    loaded.loadScores(store);
    require(loaded.scores.size() == 1 && loaded.settings.best == game.score.points &&
            loaded.scores[0].result.chipSuper() == 1 && loaded.scores[0].speed == 410 && loaded.scores[0].previousBest == 12000 && loaded.scores[0].result.miss == game.score.miss,"restore local scores and judgments");
    const auto& saved=loaded.scores[0].result.split;
    require(saved.longError>0 && saved.laserError>0 &&
            saved.longError==game.score.split.longError && saved.laserError==game.score.split.laserError,
            "hold and laser errors round trip separately");
    Scene scene;
    scene.advance.fill(36);
    auto display = drawText(scene,game);
    require(display.find("BEST00012000NEW+") != std::string::npos,"record compares with the pre-play best");
    auto worse = game.scores.back();
    worse.previousBest = worse.result.points;
    worse.result.points -= 1000;
    store.clear();
    worse.write(store);
    store.seekg(0);
    loaded.loadScores(store);
    step(loaded);
    loaded.update(rest(),0);
    require(loaded.scores.size() == 2 && loaded.topPlay == 0 &&
            drawText(scene,loaded).find("LAST-00001000") != std::string::npos,"latest delta survives a restart");
    aim(loaded,Game::ScoresRow,loaded.rowX(Game::ScoresRow));
    require(loaded.page == Page::Scores,"song select opens local scores");
    loaded.update(rest(),0);
    auto inspect = rest();
    inspect.rightScroll = -1;
    loaded.update(inspect,0);
    require(loaded.scoreIndex == 1 && loaded.enabled(loaded.selected),"scroll to older score with right stick");
    inspect=rest();
    inspect.pointing=true;
    inspect.cursor={-0.5f,Game::scoreRowY(0),PanelZ};
    loaded.update(inspect,0);
    require(loaded.hoveredScore()==0 && loaded.scoreIndex==1 &&
            drawText(scene,loaded).find("Playbackrate100%")!=std::string::npos,"hover previews run settings");
    inspect.down[Input::RightTrigger]=true;
    loaded.update(inspect,0);
    require(loaded.scoreIndex==0,"click keeps score selected");
    step(loaded,0,true);
    require(loaded.page == Page::Ready,"scores return to song select");
}

static void modeSelectionTests(const Chart& chart)
{
    Game game(chart);
    Scene scene;
    scene.advance.fill(36);
    aim(game,2);
    for (Mode mode : {Mode::Point,Mode::Dial,Mode::Arc,Mode::Wrist,Mode::Knob})
    {
        aim(game,4,Game::modeX(int(mode)));
        const auto text = drawText(scene,game);
        require(game.settings.mode == mode && text.find("WristDialArcPointKnob") != std::string::npos &&
                text.find(std::string(game.settings.modeName())+":") != std::string::npos,
                "each Settings tile selects directly and identifies the active mode");
    }
    step(game);
    require(game.settings.mode == Mode::Wrist,"A wraps the mode selection");
    game.update(rest(),0);
    Input in = rest();
    in.horizontal = -1;
    game.update(in,0);
    require(game.settings.mode == Mode::Knob,"left flick wraps back to Knob");
    step(game,0,true);
    aim(game,0);
    require(game.page == Page::Ready && game.settings.mode == Mode::Knob,
            "Ready immediately identifies the mode from Settings");
    aim(game,Game::FirstLaser+int(Mode::Point),game.rowX(Game::FirstLaser));
    in = rest();
    in.aim[0] = {LaneRadius,StrikeY,StrikeZ};
    game.update(in,0);
    require(game.dial[0] > 0.8f,"Point preview moves before switching");
    in.down[Input::X] = true;
    game.update(in,0);
    require(game.settings.mode == Mode::Knob && game.dial[0] == 0,"X switches mode and resets the dial on the same frame");
    in.down[Input::X] = false;
    in.grips[0] = yaw(12);
    game.update(in,0);
    require(game.dial[0] > 0.35f && game.dial[1] == 0,"first clockwise turn drives only the left preview");
    in.grips[1] = yaw(-12);
    game.update(in,0);
    require(game.dial[1] < -0.35f && game.movement[0] == 0,"counterclockwise turn drives only the right preview");
    in.center = true;
    in.grips = {yaw(179),yaw(-179)};
    game.update(in,0);
    require(!game.centered && game.dial[0]>.35f && game.dial[1]<-.35f,"relative knobs ignore center");
    const auto beforeSeam=game.dial;
    in.center = false;
    in.grips = {yaw(-179),yaw(179)};
    game.update(in,0);
    require(std::abs(game.dial[0]-beforeSeam[0]-.0667f)<.01f && std::abs(game.dial[1]-beforeSeam[1]+.0667f)<.01f,
            "both Ready turns cross the seam by two degrees");
    in.grips = {yaw(176),yaw(-176)};
    game.update(in,0);
    require(game.movement[0] < 0 && game.movement[1] > 0,"turns reverse independently without delay");
    in.tracked[0] = false;
    game.update(in,0);
    in = rest();
    in.grips = {roll(12),Rotation{0.6f,0,0,0.8f}};
    game.update(in,0);
    require(!game.dial[0] && !game.dial[1],"recovered preview starts from the returned poses");
    in.grips[1] = yaw(12)*in.grips[1];
    game.update(in,0);
    require(game.dial[1] > 0.35f && !game.dial[0],"tilted hand still turns about stage up");
    aim(game,Game::FirstLaser+int(Mode::Arc),game.rowX(Game::FirstLaser));
    step(game,0,true);
    step(game,0,true);
    aim(game,2);
    require(game.page == Page::Settings && game.settings.mode == Mode::Arc,"Ready choice survives return to Settings");
}

static void centerTests(const Chart& chart, int hz)
{
    Game game(chart);
    game.settings.menu = {195,90};
    game.settings.mode = Mode::Arc;
    step(game);
    Input in = rest();
    in.frameSeconds = 1.f/hz;
    game.update(in,0);
    Scene scene;
    scene.advance.fill(39);
    auto notice = [&] { return drawText(scene,game).find("Handscentered") != std::string::npos; };
    require(!notice(),"automatic preview calibration is silent");
    in.hands = {Point{-0.18f,-0.41f,-0.70f},Point{0.26f,-0.23f,-0.48f}};
    in.center = Input::RightStick;
    in.horizontal = 1;
    in.setAim(1,{0.1f,game.rowY(2)*game.menuLayout().scale(),-0.4f},game.menuLayout());
    game.update(in,0);
    require(game.centered && game.pulse[0] > 0 && game.pulse[1] > 0 && notice(),
            "right stick confirms both hands on the click frame");
    const auto line = TrackLayout(game).deck(0,0);
    // Menu comfort scales the panel but never the controller indicators.
    for (int h = 0; h < 2; ++h)
    {
        bool found = false;
        const auto hand=in.hands[h];
        for (const auto& v : scene.vertices)
        {
            const auto p = v.position;
            if (p.z == hand.z && v.a == 186 && std::hypot(p.x-hand.x,p.y-hand.y) < 0.022f)
                found = true;
        }
        require(found,"each marker follows the real controller in the chart menu");
    }
    for (int i = 0; i < hz; ++i)
    {
        game.update(in,0);
        require(!game.centered && !game.pulse[0] && !game.pulse[1],"held stick cannot pulse again");
    }
    require(!notice(),"confirmation expires while held");
    in.center |= Input::LeftStick;
    game.update(in,0);
    require(game.centered && notice(),"fresh left click works while right stick stays down");
    in.center = 0;
    game.update(in,0);
    require(game.selected == 0 && game.settings.speed == 400 && game.settings.mode == Mode::Arc &&
            game.menuLayout().distanceCm == 195 && game.menuLayout().scalePercent == 90,
            "click deflection and ray motion cannot change the selected row, speed, mode or layout");
    in.horizontal = 0;
    in.down[Input::A] = true;
    game.update(in,0);
    const auto started = TrackLayout(game).deck(0,0);
    require(game.page == Page::Playing && started.y == line.y && started.z == line.z,
            "Start keeps the manually aligned deck");
    in.down[Input::A] = false;
    in.down[Input::LeftGrip] = true;
    game.update(in,2.f);
    in.center = Input::Y;
    game.update(in,2.02f);
    require(game.centered && notice() && game.time == 2.02f && game.score.combo == 1 && game.score.perfect == 1,
            "Y confirms without breaking play or hiding the current judgment");
    game.suspend();
    in.center = 0;
    game.update(in,0);
    in.center = Input::LeftStick;
    in.hands[0].z -= 0.1f;
    game.update(in,0);
    require(game.centered && notice() && game.page == Page::Paused && game.time == 2.02f &&
            game.score.combo == 1 && game.centers[0].z == in.hands[0].z,"paused center is immediate and does not resume");
    in.tracked[0] = false;
    game.update(in,0);
    require(!notice() && !game.centered,"tracking loss supersedes confirmation");
}

static void timingTests(const Chart& chart, const std::vector<float>& pcm)
{
    // Exercise the callback's stereo renderer across non-aligned buffer edges.
    constexpr int beat = SampleRate*Beat;
    std::array<float,514> block;
    std::array<bool,12> audible{};
    for (int start = 0; start < 13*beat; start += 257)
    {
        renderMetronome(block.data(),start,257,pcm);
        for (int i = 0; i < 257; ++i)
        {
            const int frame = start+i;
            const float sample = block[2*i];
            require(sample == block[2*i+1] && std::abs(sample) <= 1,"metronome stereo levels");
            if (frame >= 12*beat || frame%beat >= beat/4)
                require(sample == 0,"no song bleed or clicks past the exercise");
            else if (std::abs(sample) > 0.05f) audible[frame/beat] = true;
        }
    }
    require(std::all_of(audible.begin(),audible.end(),[](bool heard) { return heard; }),
            "four audible count-in clicks and eight tap beats");

    Game game(chart);
    const int best = 987654;
    game.settings.best = best;
    game.settings.mode = Mode::Knob;
    game.settings.offsetMs = 30;
    aim(game,2);
    aim(game,3);
    Scene scene;
    scene.advance.fill(36);
    auto start = [&] {
        step(game);
        require(game.page == Page::Metronome && game.usesAudio() && !game.timing.count,
                "start and retry begin a fresh exercise");
        game.update(rest(),0);
    };
    auto tap = [&](float t) {
        auto in = rest();
        in.down[Input::A] = true;
        game.update(in,t);
        game.update(rest(),t+0.02f);
    };
    auto measure = [&](int offset) {
        start();
        tap(0.5f);
        tap(1.5f);
        require(!game.timing.count,"count-in taps ignored");
        for (int i = 0; i < 8; ++i)
            tap(2+i*Beat+offset*0.001f);
        game.update(rest(),6);
        require(game.page == Page::Timing && !game.usesAudio() && game.timing.hasPreview() &&
                game.timing.suggestedMs == std::clamp(offset,-150,150),"signed absolute suggestion from raw click times");
    };
    measure(80);
    require(game.settings.offsetMs == 30 && drawText(scene,game).find("Suggested:+80ms") != std::string::npos,
            "preview shows the suggestion without committing");
    step(game,0,true);
    require(game.page == Page::Settings && game.selected == 3 && game.settings.offsetMs == 30,"cancel preview");
    step(game);
    start();
    for (int i = 0; i < 8; ++i) tap(2+i*Beat+(i%2 ? 0.09f : -0.09f));
    game.update(rest(),6);
    require(!game.timing.hasPreview() && game.settings.offsetMs == 30 &&
            drawText(scene,game).find("steady") != std::string::npos,"inconsistent taps require retry");
    start();
    for (int i = 0; i < 8; ++i) tap(2+i*0.025f);
    game.update(rest(),6);
    require(!game.timing.hasPreview() && game.timing.count == 1,"repeated taps on one click do not qualify");
    start();
    for (int i = 0; i < 8; ++i) { tap(2+i*Beat); tap(2.12f+i*Beat); }
    game.update(rest(),6);
    require(!game.timing.hasPreview(),"double tapping throughout is not a steady single beat");
    start();
    for (int i = 0; i < 7; ++i) tap(2+i*Beat+(i == 2 ? -0.12f : 0.06f));
    auto held = rest();
    held.down[Input::A] = true;
    game.update(held,5.57f);
    game.update(held,6);
    game.update(held,0);
    require(game.page == Page::Timing && game.timing.suggestedMs == 60 && game.settings.offsetMs == 30,
            "isolated outlier does not skew a steady beat and held final tap cannot confirm");
    aim(game,1);
    tap(2.01f);
    game.suspend();
    require(game.page == Page::Timing && !game.usesAudio() && !game.timing.count && !game.timing.hasPreview(),
            "focus loss stops the metronome and discards the partial attempt");
    start();
    game.update({},2.1f);
    require(game.page == Page::Timing && !game.usesAudio() && game.settings.offsetMs == 30,
            "controller interruption preserves calibration");
    start();
    auto cancel = rest();
    cancel.back = true;
    game.update(cancel,2.5f);
    require(game.page == Page::Settings && !game.usesAudio() && game.settings.offsetMs == 30,"cancel while listening");
    for (int offset : {-190,190,0,-80,80})
    {
        step(game);
        measure(offset);
        step(game);
        std::stringstream stored;
        game.settings.save(stored);
        Settings loaded;
        loaded.load(stored);
        require(loaded.offsetMs == std::clamp(offset,-150,150) && loaded.best == best && loaded.mode == Mode::Knob,
                "confirmed offset persists without changing either best or mode");
        {
            Game song(chart);
            song.settings = loaded;
            step(song);
            step(song);
            auto first = rest();
            first.down[Input::LeftGrip] = true;
            song.update(first,2.f+loaded.offsetMs*0.001f);
            require(song.score.perfect == 1 && song.score.combo == 1 && std::abs(song.time-2.f)<0.00001f,
                    "the chart applies the confirmed correction exactly once");
        }
    }
    step(game);
    aim(game,1);
    require(game.settings.offsetMs == 80 && game.timing.suggestedMs == 0,"reset is only a preview");
    aim(game,2);
    require(game.settings.offsetMs == 80,"cancel reset");
    step(game);
    aim(game,1);
    step(game);
    require(game.page == Page::Settings && game.settings.offsetMs == 0 && game.settings.best == best &&
            game.score.total == 0,"confirmed reset clears only timing; exercise has no score");
}

static void judgmentSplits(const Chart& chart)
{
    Game game(chart);
    step(game);
    step(game);
    // First six chips land on opposite sides of each timing band.
    const float delta[]={-.08f,.08f,-.03f,.03f,-.20f,.20f};
    for (int i=0;i<6;++i)
    {
        const auto note=chart.notes[i];
        auto in=rest();
        game.update(in,note.start-.25f);
        in.down[note.lane]=true;
        game.update(in,note.start+delta[i]);
        require(game.hits[note.lane].rating==(i<2 ? Rating::Good : i<4 ? Rating::Perfect : Rating::Miss)
                && game.hits[note.lane].noteTime==note.start,"early and late judgments reach their own lane");
    }
    const auto& score=game.score;
    require(score.split.earlyNear==1 && score.good==2,"early and late near");
    require(score.split.earlyCritical==1 && score.critical()==2,"early and late critical");
    require(score.split.earlyError==1 && score.chipError()==2,"early and late chip error");
}

static void hudTests(const Chart& chart)
{
    for (int us : {-21000,-20800,0,20800,21000})
    {
        Game trial(chart);
        step(trial);
        step(trial);
        Input in = rest();
        in.down[0] = true;
        trial.update(in,2.f+us*0.000001f);
        const bool precise = std::abs(us)<=20800;
        require(trial.score.super==int(precise) && trial.score.perfect==1 &&
                trial.hits[0].rating==(precise ? Rating::Super : Rating::Perfect),
                "SUPER splits USC perfects at both edges of the chip window");
    }
    Game game(chart);
    game.settings.arcade = false;
    step(game);
    step(game);
    Scene scene;
    scene.advance.fill(39);
    auto in = rest();
    in.down[Input::LeftGrip] = true;
    game.update(in,2.f);
    auto text = drawText(scene,game);
    require(text.find("LGLTRTRG") == std::string::npos && text.find("XFX") == std::string::npos &&
            text.find("AFX") == std::string::npos,"button legends stay off the highway");
    require(text.find("SCORE") != std::string::npos && text.find("CHAIN1SUPER") != std::string::npos &&
            text.find("RATE") != std::string::npos,"first judgment shares the HUD with labeled score, combo and gauge");
    auto criticalAlpha = [&](float t) {
        game.update(rest(),t);
        scene.draw(game);
        for (const auto& v : scene.vertices)
            if (v.position.z == StrikeZ && v.position.x < -0.15f && v.u >= 0 && v.r) return int(v.a);
        return 0;
    };
    const int onset = criticalAlpha(2.f), peak = criticalAlpha(2.07f), tail = criticalAlpha(2.2f);
    require(onset>0 && peak>onset && tail>0 && tail<peak && !criticalAlpha(2.33f),"lane label fades in and out");
    in = rest();
    in.down[Input::LeftTrigger] = true;
    game.update(in,2.58f);
    require(drawText(scene,game).find("CHAIN2NEAR") != std::string::npos,"near replaces critical without breaking combo");
    game.update(rest(),3.28f);
    require(drawText(scene,game).find("CHAIN0ERROR") != std::string::npos,"miss resets the displayed combo immediately");
    game.update(rest(),3.61f);
    require(drawText(scene,game).find("ERROR") == std::string::npos,"old judgment clears between notes");

    // Digits must not drift as the score rolls over into its eighth place.
    auto scorePositions = [&](int points) {
        game.score.points = points;
        scene.draw(game);
        std::vector<float> positions;
        for (size_t i = 0; i < scene.vertices.size(); i += 6)
        {
            const auto& v = scene.vertices[i];
            if (v.u < 0 || v.position.x < 0.4f || v.position.y < 0.43f) continue;
            const int glyph = asciiGlyph(v);
            if (glyph >= '0' && glyph <= '9') positions.push_back(v.position.x);
        }
        return positions;
    };
    const auto before = scorePositions(9999999);
    require(before.size() == 8 && before == scorePositions(10000000),"score column holds steady at maximum score");
    game.score.combo = game.score.total;
    game.score.gauge = 1;
    game.score.clear = true;
    text = drawText(scene,game);
    require(text.find("SCORE10000000") != std::string::npos && text.find("RATE100%") != std::string::npos &&
            text.find("CHAIN"+std::to_string(game.score.total)) != std::string::npos,"maximum values remain readable");
}

static void countInTests(const Chart& chart, int hz)
{
    Game game(chart);
    game.settings.arcade = false;
    game.settings.speed = hz == 72 ? 50 : hz == 90 ? 100 : 250;
    step(game);
    step(game);
    Scene scene;
    scene.advance.fill(36);
    Input in = rest();
    in.frameSeconds = 1.f/hz;
    auto check = [&](int remaining) {
        const auto text = drawText(scene,game);
        if (remaining)
            require(text.find(std::to_string(remaining)+"First:Leftgrip") != std::string::npos &&
                    text.find("CHAIN") == std::string::npos,"count and opening control match the song beat");
        else
            require(text.find("First:") == std::string::npos && text.find("CHAIN") != std::string::npos,
                    "play immediately replaces the countdown with the normal HUD");
    };
    check(4);
    for (int frame = 0; frame < 2*hz; ++frame)
    {
        game.update(in,frame/float(hz));
        if (frame%(hz/2) == 0 || (frame+1)%(hz/2) == 0) check(4-frame/(hz/2));
    }
    // The first note still has its ordinary white face on the approaching deck.
    const Point edge = TrackLayout(game).deck(-0.255f,2.f-game.time);
    bool visible = false;
    for (size_t i = 0; i < scene.vertices.size(); i += 6)
    {
        const auto& a = scene.vertices[i];
        const auto& b = scene.vertices[i+1];
        if (a.finish == Finish::Chip && a.r == 255 && a.g == 255 && a.b == 255 && std::abs(a.position.z-edge.z) < 0.00001f &&
            std::abs((a.position.x+b.position.x)/2-edge.x) < 0.00001f) visible = true;
    }
    require(visible,"count-in keeps the opening note visible");
    in.down[Input::LeftGrip] = true;
    game.update(in,2.f);
    check(0);
    require(game.score.perfect == 1 && game.score.combo == 1 &&
            drawText(scene,game).find("SUPER") != std::string::npos,"first playable beat shows the judgment immediately");

    for (int attempt = 0; attempt < 3; ++attempt)
    {
        game.suspend();
        aim(game,1);
        step(game);
        require(game.page == Page::Playing && game.score.combo == 0,"restart keeps the chart and resets combo");
        check(4);
        in.down[Input::LeftGrip] = false;
        game.update(in,1.1f); // Dropped frames skip directly to the audible beat.
        check(2);
        game.update(in,1.1f);
        check(2);
        if (attempt == 0) continue; // Retry before the countdown has finished.
        in.down[Input::LeftGrip] = attempt == 1;
        game.update(in,attempt == 1 ? 1.98f : 2.f+1.f/hz);
        check(0);
        if (attempt == 1) require(game.score.perfect == 1,"early valid hit is not hidden by the countdown");
        else require(game.score.perfect == 0 && game.score.miss == 0,"late frame clears the cue even without a hit");
    }
}

static void perfectRun(const Chart& chart, int hz, Mode mode = Mode::Wrist)
{
    Game game(chart);
    game.settings.mode = mode;
    game.settings.speed = hz == 72 ? 50 : hz == 90 ? 100 : 250;
    bool gate = false, crusher = false, laser = false;
    step(game);
    step(game);
    require(game.page == Page::Playing,"menu start");
    Scene scene;
    for (int frame = 0; frame <= hz * 50; ++frame)
    {
        float t = frame / float(hz);
        Input in = rest();
        in.frameSeconds = 1.f/hz;
        for (auto& n : chart.notes)
            if (t >= n.start && t < std::max(n.start+0.08f,n.end)) in.down[n.lane] = true;
        for (auto& s : chart.sweeps)
        {
            if (t < s.start || t > s.end) continue;
            float x = s.at(t);
            if (mode == Mode::Knob)
            {
                in.grips[s.hand] = yaw(x*28 + std::copysign(2.f,x));
                continue;
            }
            in.hands[s.hand].x = rest().hands[s.hand].x + reach*x;
            in.hands[s.hand].y = rest().hands[s.hand].y + heightAt(x);
            in.aim[s.hand] = {LaneRadius*x,StrikeY,StrikeZ};
            in.grips[s.hand] = roll(x*28 + std::copysign(2.f,x));
        }
        // Elise's four analog holds start at 10, 11, 12 and 13 seconds.
        // Press firmly, then maintain pressure between the release and press thresholds.
        const bool analog = hz == 90 && t >= 10 && t < 14;
        auto sampleHold = [&] {
            const float pressure = frame % hz == 0 ? 0.8f : 0.45f;
            in.setHand(0,t >= 12 && t < 13 ? pressure : 0,t < 11 ? pressure : 0,false,game.input);
            in.setHand(1,t >= 13 ? pressure : 0,t >= 11 && t < 12 ? pressure : 0,false,game.input);
        };
        if (analog) sampleHold();
        if ((analog && frame % hz == hz/2) || (hz == 90 && (t == 15.5f || t == 18.5f)))
        {
            const int combo = game.score.combo;
            const float pausedAt = game.time;
            const int hand = t == 10.5f || t == 12.5f ? 0 : 1;
            const auto held = game.buttons;
            for (int i = 0; i < 3; ++i)
            {
                Input lost = in;
                if (mode == Mode::Arc) lost.positioned[hand] = false;
                else if (mode == Mode::Point) lost.aimPositioned[hand] = false;
                else lost.tracked[hand] = false;
                lost.setHand(hand,0,0,false,game.input);
                game.update(lost,60);
            }
            if (analog) sampleHold();
            const auto center = game.centers[hand];
            in.hands[hand].x += 0.08f;
            in.back = t == 13.5f;
            game.update(in,0);
            game.update(in,0);
            require(game.page == Page::Paused,"reacquiring a held note or laser cannot resume, even with B held");
            in.back = false;
            game.update(in,0);
            in.back = true;
            game.update(in,0);
            require(game.page == Page::Playing && game.time == pausedAt && game.score.combo == combo &&
                    game.buttons == held,"fresh B resumes the same replay without releasing the held lane");
            require(game.centers[hand].x == center.x && !game.centered,"recovered pose does not overwrite calibration");
            in.hands[hand].x -= 0.08f;
        }
        game.update(in,t);
        gate |= game.effects.gate > 0;
        crusher |= game.effects.crush > 0;
        laser |= game.effects.laser > 0;
        if (frame % hz == 0)
        {
            scene.draw(game);
            require(!scene.vertices.empty() && scene.vertices.size()%6 == 0,"scene geometry");
        }
    }
    require(gate && crusher && laser,"chart drives USC effects");
    auto& score = game.score;
    require(score.clear && score.gauge >= 0.7f && score.grade == "PUC","normal clear");
    std::cerr << "hits " << score.perfect << "/" << score.total << " near " << score.good << " errors " << score.miss << '\n';
    require(game.page == Page::Results && score.perfect == score.total,"perfect replay");
    require(score.super==score.total && score.split.longHit>0 && score.split.laserHit>0 &&
            score.chipSuper()>0 && score.critical()==0,"all perfect tick types count exactly once");
    require(score.points == 10000000 && game.settings.best == 10000000,"high score");
    std::cout << hz << " Hz " << "Elise" << " perfect " << score.perfect << '\n';
    step(game);
    require(game.page == Page::Playing && game.score.combo == 0,"retry resets game");
    game.update(rest(),2.36f);
    require(game.score.miss == 1,"miss at first note");
    game.suspend();
    require(game.page == Page::Paused,"focus loss pauses");
    auto saved = game.settings.speed;
    aim(game,3);
    game.update(rest(),0);
    Input adjust = rest();
    adjust.horizontal = saved == 250 ? -1 : 1;
    game.update(adjust,0);
    aim(game,1);
    require(game.page == Page::Paused && game.noteSpeed() == (saved == 250 ? 240 : saved+10) && game.settings.speed == saved,"paused chart speed");
    step(game);
    require(game.page == Page::Playing && game.score.miss == 1,"resume preserves score");
    game.update({},3);
    require(game.page == Page::Paused,"tracking loss pauses");
    aim(game,2);
    require(game.page == Page::Ready,"pause to song select");
}

static void startFull(Game& game, Mode mode)
{
    game.settings.mode = mode;
    step(game);
    step(game);
    require(game.page == Page::Playing,"song");
}

static void knobRecovery(const Chart& chart)
{
    Game game(chart);
    startFull(game,Mode::Knob);
    auto in = rest();
    in.grips[0] = roll(18);
    in.hands[1].x += 0.15f;
    game.update(in,0.1f);
    require(!game.dial[0] && !game.dial[1],"roll and hand translation do not steer the tabletop knobs");
    in.grips[0] = yaw(12)*in.grips[0];
    in.grips[1] = yaw(-12);
    in.down[Input::LeftGrip] = true;
    game.update(in,2.f);
    require(game.score.combo == 1 && game.movement[0] > 0 && game.movement[1] < 0,
            "simultaneous knob turns do not interfere with button judgments");
    in.center = true;
    game.update(in,2.02f);
    require(!game.centered && game.dial[0]>0 && game.dial[1]<0 && game.score.combo == 1,
            "encoder turns persist through thumbstick clicks");
    game.update({},3.f);
    in = rest();
    in.grips = {yaw(34),yaw(-36)};
    game.update(in,0);
    require(game.page == Page::Paused,"regaining tracking requires deliberate resume");
    in.back = true;
    game.update(in,0);
    in.back = false;
    game.update(in,2.04f);
    require(game.page == Page::Playing && game.score.combo == 1 && !game.movement[0] && !game.movement[1],
            "Knob ignores turns made while untracked");
    in.grips = {yaw(30),yaw(-32)};
    game.update(in,2.06f);
    require(game.movement[0] < 0 && game.movement[1] > 0,"both knobs respond immediately after recovery");
}

static void trackingRecovery(const Chart& chart, Mode mode)
{
    Game game(chart);
    game.settings.mode = mode;
    step(game);
    step(game);
    // Stop inside the hit windows of the right trigger and A (also menu controls).
    for (int frame = 0; frame <= 650; ++frame)
    {
        const float t = frame/100.f;
        Input in = rest();
        for (const auto& note : chart.notes)
            if (note.start == t) in.down[note.lane] = true;
        game.update(in,t);
        if (frame != 298 && frame != 648) continue;
        const auto lane = frame == 298 ? Input::RightTrigger : Input::A;
        const auto saved = game.score;
        require(saved.combo > 0 && saved.points > 0,"earned combo before interruption");
        auto frozen = [&] {
            require(game.page == Page::Paused && game.time == t &&
                    game.score.points == saved.points && game.score.combo == saved.combo &&
                    game.score.miss == 0 && game.score.gauge == saved.gauge && !game.centered &&
                    !game.pulse[0] && !game.pulse[1],"tracking pause freezes progress and feedback");
        };
        Input lost = rest();
        if (frame == 298) lost.tracked[0] = false;
        else if (mode == Mode::Arc) lost.positioned[1] = false;
        else if (mode == Mode::Point) lost.aimPositioned[1] = false;
        else lost.tracked[1] = false;
        game.update(lost,60);
        frozen();
        require(!game.enabled(0) && game.enabled(1) && game.enabled(2),"only Resume disabled");
        lost.pointing = true;
        lost.cursor = {0,game.rowY(0),PanelZ};
        for (int action = 0; action < 4; ++action)
        {
            game.update(lost,60);
            Input press = lost;
            press.down[Input::A] = action == 0;
            press.down[Input::RightTrigger] = action == 1;
            press.back = action == 2;
            press.center = action == 3;
            game.update(press,60);
            frozen();
            game.update(lost,60);
            // A disconnected controller may report a new press as it reconnects.
            press.tracked = press.positioned = press.aimPositioned = {true,true};
            game.update(press,60);
            game.update(press,60);
            frozen();
            require(game.waitingForRelease(),"held controls must be released after reacquisition");
            game.update(lost,60);
        }
        game.update(rest(),60);
        frozen();
        require(game.enabled(0) && !game.waitingForRelease(),"ready for deliberate resume");
        in.pointing = lane == Input::RightTrigger;
        in.cursor = lost.cursor;
        in.down[lane] = true;
        game.update(in,60);
        require(game.page == Page::Playing && game.time == t,"fresh selection resumes without ticking");
        game.update(in,t+0.005f);
        require(game.score.points == saved.points && game.score.combo == saved.combo && !game.pulse[1],
                "held Resume control does not hit the impending note");
    }
    require(game.score.perfect == 10 && game.score.combo == 10 && !game.score.miss,
            "fresh presses after both interruptions continue the combo");
}

static void analogRelease(const Chart& chart)
{
    Game game(chart);
    step(game);
    step(game);
    auto sample = [&](float pressure, bool tracked, bool back = false) {
        Input in = rest();
        in.tracked[1] = tracked;
        in.back = back;
        in.setHand(1,pressure,pressure,false,game.input);
        game.update(in,0.5f);
    };
    sample(0.8f,true);
    sample(0.45f,true);
    sample(0,false);
    sample(0.34f,true);
    sample(0.9f,false); // Stale pressure must not turn the released lanes back on.
    sample(0.45f,true);
    require(game.page == Page::Paused && !game.waitingForRelease(),
            "a real release followed by partial pressure is not a trigger press");
    sample(0.45f,true,true);
    require(game.page == Page::Playing && !game.buttons[Input::RightTrigger] && !game.buttons[Input::RightGrip],
            "released analog holds stay released on B resume");
    sample(0.6f,true);
    require(game.buttons[Input::RightTrigger] && game.buttons[Input::RightGrip],
            "fresh analog presses work after a genuine release");
}

static void trackingExits(const Chart& chart, Mode mode)
{
    for (int missing : {0,1})
    for (int row : {1,2})
    {
        Game game(chart);
        game.settings.mode = mode;
        step(game);
        step(game);
        Input in = rest();
        if (mode == Mode::Arc) in.positioned[missing] = false;
        else if (mode == Mode::Point) in.aimPositioned[missing] = false;
        else in.tracked[missing] = false;
        in.down[Input::X] = missing == 0;
        in.back = in.down[Input::A] = in.down[Input::RightTrigger] = missing == 1;
        in.center = true;
        game.update(in,60);
        game.update(in,60);
        require(game.page == Page::Paused && !game.centered,"stale actions cannot activate on loss");
        in.pointing = true;
        if (missing == 0)
        {
            in.cursor = {0,game.rowY(row),PanelZ};
            game.update(in,60);
            in.down[Input::RightTrigger] = true;
            in.horizontal = 1; // A late stick sample must not consume the trigger edge.
        }
        else
        {
            in.cursor = {0,game.rowY(3-row),PanelZ}; // Stale pointer over the other exit.
            in.scroll = row == 1 ? -1 : 1;
            game.update(in,60);
            in.scroll = 0;
            in.down[Input::X] = true;
        }
        game.update(in,60);
        require(game.page == Page::Ready,
                "remaining hand can choose either exit despite stuck controls on the missing hand");
    }
}

// Measure the free pointer or locked light on the aim plane, excluding deck rails,
// ribbon glow and the wider diamond spanning the capture badge.
static void checkPointMarkers(const Scene& scene, Point left, Point right)
{
    for (int h = 0; h < 2; ++h)
    {
        float minX = 1, maxX = -1, minY = 1, maxY = -1;
        for (size_t i = 0; i < scene.vertices.size(); i += 6)
        {
            const auto& v = scene.vertices[i];
            if (v.finish == Finish::Halo && v.a == 245 && v.r == (h ? 255 : 84) && v.position.z == StrikeZ)
            {
                minX = v.position.x;
                maxY = v.position.y;
                maxX = scene.vertices[i+2].position.x;
                minY = scene.vertices[i+2].position.y;
                break;
            }
            if (v.a != 255 || v.r != (h ? 255 : 84) || v.position.z != StrikeZ ||
                scene.vertices[i+2].position.z != StrikeZ ||
                std::abs(scene.vertices[i+2].position.x-v.position.x) > 0.02f) continue;
            minX = std::min(minX,v.position.x);
            maxX = std::max(maxX,v.position.x);
            minY = std::min(minY,v.position.y);
            maxY = std::max(maxY,v.position.y);
        }
        const Point expected = h ? right : left;
        require(minX < maxX && minY < maxY &&
                std::abs((minX+maxX)*0.5f-expected.x) < 0.00001f &&
                std::abs((minY+maxY)*0.5f-expected.y) < 0.00001f,
                "Point marker follows the measured ray when free and the scored ribbon when captured");
    }
}

static void pointHeightTests(const Chart& chart)
{
    Game menu(chart);
    aim(menu,2);
    aim(menu,1);
    aim(menu,2);
    const int range = menu.settings.range, deadZone = menu.settings.deadZone;
    aim(menu,4,Game::modeX(int(Mode::Point)));
    require(menu.settings.mode == Mode::Point && menu.settings.strikeY() == StrikeY,
            "Point starts at the original strike height");
    const auto rows = menu.choices();
    require(rows[1].find("Laser Height") != std::string::npos && rows[2] == "Reset Height",
            "Point exposes height adjustment and reset");

    auto flick = [&](int direction)
    {
        Input in = rest();
        menu.update(in,0);
        in.horizontal = direction;
        menu.update(in,0);
        menu.update(in,0);
    };
    aim(menu,1);
    require(menu.settings.laserHeightCm() == 5,"pointer raises Point height by five centimeters");
    for (int expected : {10,15,15})
    {
        flick(1);
        require(menu.settings.laserHeightCm() == expected,"one step per flick and upper height clamp");
    }
    for (int expected : {10,5,0,-5,-10,-15,-15})
    {
        flick(-1);
        require(menu.settings.laserHeightCm() == expected,"five centimeter steps and lower height clamp");
    }
    require(menu.settings.range == range && menu.settings.deadZone == deadZone,
            "Point adjustments preserve wrist settings");

    Game reference(Chart{});
    reference.centers = menu.centers = rest().hands;
    for (Mode mode : {Mode::Knob,Mode::Wrist,Mode::Dial,Mode::Arc})
    {
        aim(menu,4,Game::modeX(int(mode)));
        reference.settings.mode = mode;
        require(menu.settings.mode == mode && menu.settings.strikeY() == StrikeY,
                "Point height does not change other modes' strike height");
        const TrackLayout actual(menu), original(reference);
        for (float t : {0.f,0.5f,1.f})
        {
            const Point a = actual.deck(0.17f,t), b = original.deck(0.17f,t);
            require(a.x == b.x && a.y == b.y && a.z == b.z,
                    "Point height leaves other modes' deck geometry unchanged");
        }
        const auto choices = menu.choices();
        require(choices[1].find(mode == Mode::Knob ? "Knob range" : "Wrist range") != std::string::npos &&
                choices[2].find("Dead zone") != std::string::npos,
                "non-Point modes retain range and dead zone controls");
    }
    aim(menu,4,Game::modeX(int(Mode::Point)));
    require(menu.settings.mode == Mode::Point && menu.settings.laserHeightCm() == -15,
            "returning to Point preserves its selected height");
    require(std::abs(TrackLayout(menu).deck(0,0).y-(StrikeY-0.15f)) < 0.00001f,
            "menu adjustment lowers the Point deck");
    aim(menu,2);
    require(menu.settings.laserHeightCm() == 0 && menu.settings.strikeY() == StrikeY &&
            TrackLayout(menu).deck(0,0).y == StrikeY,"reset restores the original Point deck");
    require(menu.settings.range == range && menu.settings.deadZone == deadZone,
            "height reset preserves wrist settings");

    for (int cm = -15; cm <= 15; cm += 5)
    {
        Game point(chart);
        point.settings.arcade = false;
        point.settings.assist = 50;
        point.settings.mode = Mode::Point;
        for (int i = 0; i < std::abs(cm)/5; ++i)
            point.settings.adjustLaserHeight(cm < 0 ? -1 : 1);
        const float expectedY = StrikeY + cm/100.f;
        require(std::abs(point.settings.strikeY()-expectedY) < 0.00001f,
                "Point converts the selected height to world coordinates");
        startFull(point,Mode::Point);
        const auto line = TrackLayout(point).deck(0,0);
        require(std::abs(line.y-expectedY) < 0.00001f && line.z == StrikeZ,
                "Point deck intersects the scored height without shifting the aim plane");
        Scene scene;
        Input in = rest();
        in.setAim(1,{0.22f,expectedY+0.06f,-0.4f},point.menuLayout());
        for (int i = 0; i < 18*72; ++i) point.update(in,i/72.f);

        // Approach from the original line so a fixed-height target captures too early.
        const float side = cm > 0 ? -1.f : 1.f;
        in.setAim(0,{0,expectedY+side*0.12f,-0.4f},point.menuLayout());
        point.update(in,18.f);
        require(!point.onPath[0] && point.proximity[0] > 0,
                "adjusted Point target glows before capture");
        scene.draw(point);
        checkPointMarkers(scene,in.aim[0],in.aim[1]);
        in.setAim(0,{0,expectedY,-0.4f},point.menuLayout());
        point.update(in,18.014f);
        require(point.onPath[0] && !point.onPath[1] && point.pulse[0] > 0,
                "Point captures at the selected height");
        in.setAim(0,{0,expectedY+side*0.12f,-0.4f},point.menuLayout());
        point.update(in,18.028f);
        require(point.onPath[0],"adjusted Point target retains its wider release range");
        in.center = Input::RightStick;
        point.update(in,18.035f);
        require(point.centered && point.onPath[0] && point.movement[0] == 0 && point.movement[1] == 0 &&
                std::abs(point.dial[1]-in.aim[1].x/LaneRadius) < 0.00001f,
                "recenter preserves magnetic retention and cannot manufacture a Point turn");
        in.center = 0;
        scene.draw(point);
        checkPointMarkers(scene,{LaneRadius*point.lasers[0],expectedY,StrikeZ},in.aim[1]);
        in.setAim(0,{0,expectedY+side*0.16f,-0.4f},point.menuLayout());
        point.update(in,18.042f);
        require(!point.onPath[0],"Point releases beyond the adjusted target");
        scene.draw(point);
        checkPointMarkers(scene,in.aim[0],in.aim[1]);
        in.center = true;
        in.setAim(0,{0,expectedY,-0.4f},point.menuLayout());
        point.update(in,18.056f);
        require(point.centered && point.onPath[0] && point.settings.laserHeightCm() == cm,
                "recentering preserves Point height and targeting");
        scene.draw(point);
        checkPointMarkers(scene,{LaneRadius*point.lasers[0],expectedY,StrikeZ},in.aim[1]);
    }
}

static void traceTests(const Chart& chart)
{
    pointHeightTests(chart);
    Game game(chart);
    game.settings.arcade=false;
    game.settings.assist=50;
    startFull(game,Mode::Arc);
    game.centers[1].z -= 0.18f;
    for (int speed : {50,100,250})
    {
        game.settings.speed = speed;
        TrackLayout layout(game);
        float last = layout.deck(0,0).z;
        require(last >= -0.8f && last <= -0.55f,"Arc line at hand distance");
        for (float fraction : {0.f,0.25f,0.5f,1.f})
        {
            float t = fraction*game.ahead();
            Point note = layout.deck(-0.17f,t);
            require(note.z <= last,"notes approach the strike line");
            last = note.z;
            for (auto c : game.centers)
            {
                Point laser = layout.arc(c,0.6f,t);
                require(laser.z == note.z && std::abs(laser.y-note.y-heightAt(0.6f)) < 0.00001f,
                        "simultaneous notes and ribbons share depth");
            }
        }
    }
    Input in = rest();
    for (int i=0; i<18*72; ++i) game.update(in,i/72.f);
    in.hands[0].x += 0.048f;
    game.update(in,18);
    require(!game.onPath[0] && game.proximity[0] > 0,"glow before contact");
    for (int strength : {0,50,100})
    {
        Game test(chart);
        test.settings.arcade = false;
        test.settings.assist = strength;
        startFull(test,Mode::Arc);
        for (int i=0; i<18*72; ++i) test.update(rest(),i/72.f);
        test.update(in,18);
        require(test.onPath[0] == (strength == 100),"high assist reaches beyond the standard capture radius");
        auto closer = rest();
        closer.hands[0].x += 0.032f;
        test.update(closer,18.014f);
        require(test.onPath[0] == (strength > 0),"no magnetic pull beyond the ribbon at zero assist");
    }
    in.hands[0].x -= 0.016f;
    game.update(in,18.014f);
    require(game.onPath[0] && std::abs(game.lasers[0]) < 0.02f && game.dial[0] > 0.1f,
            "contact snaps without dragging raw input");
    in.hands[0].x += 0.016f;
    game.update(in,18.028f);
    require(game.onPath[0],"wider magnetic release range");
    in.hands[0].x += 0.085f;
    game.update(in,18.042f);
    require(!game.onPath[0] && game.proximity[0] == 0,"pull away releases laser");

    Input rays = rest();
    rays.setAim(0,{-0.2f,StrikeY,-0.4f},game.menuLayout());
    require(!rays.pointing && rays.aim[0].x == -0.2f,"left ray independent of menu");
    rays.setAim(1,{0.15f,StrikeY,-0.4f},game.menuLayout());
    require(rays.pointing && rays.cursor.z == PanelZ && rays.aim[1].z == StrikeZ,"right ray hits both planes");
    Game point(chart);
    point.settings.arcade = false;
    point.settings.assist = 50;
    startFull(point,Mode::Point);
    require(TrackLayout(point).deck(0,0).z == StrikeZ,"Point uses the far line");
    for (int i=0; i<=18*72; ++i) point.update(rest(),i/72.f);
    require(!point.onPath[0],"missing aim cannot hold center");
    rays.aim[0] = {0,StrikeY+0.2f,StrikeZ};
    point.update(rays,18.014f);
    require(!point.onPath[0],"high aim misses");
    rays.aim[0].y = StrikeY;
    point.update(rays,18.028f);
    require(point.onPath[0] && !point.onPath[1],"aim hits matching ribbon");
}

static void swipeTest(const Chart& chart,int hz,int h,float time,float direction,bool expected,
                      float gap = 0.44f)
{
    Game game(chart);
    game.settings.arcade = false;
    game.settings.assist = 50;
    startFull(game,Mode::Arc);
    const auto sweep = std::find_if(chart.sweeps.begin(),chart.sweeps.end(),[&](Sweep s) {
        return h == s.hand && time >= s.start && time < s.end;
    });
    require(sweep != chart.sweeps.end(),"test sweep");
    float sign = std::copysign(1.f,sweep->to-sweep->from);
    Input in = rest();
    in.frameSeconds = 1.f/hz;
    in.hands[h].y -= 0.2f;
    const int frames = std::round(0.036f*hz);
    for (int i=0; i<hz*time-frames-1; ++i) game.update(in,i/float(hz));
    for (int i=frames; i>=0; --i)
    {
        float x = sweep->at(time) - sign*(gap+direction*0.12f*i/frames);
        in.hands[h] = rest().hands[h];
        in.hands[h].x += reach*x;
        in.hands[h].y += heightAt(x);
        game.update(in,time-i/float(hz));
    }
    require(game.onPath[h] == expected,"swipe speed and direction gate");
    for (int i=1; i<=hz/6; ++i) game.update(in,time+i/float(hz));
    require(!game.onPath[h],"swipe expires");
}

static float laserAt(const Chart& chart, int hand, float time)
{
    const auto it = std::find_if(chart.sweeps.begin(),chart.sweeps.end(),[&](const Sweep& s) {
        return s.hand == hand && time >= s.start && time < s.end;
    });
    require(it != chart.sweeps.end(),"expected an active test ribbon");
    return it->at(time);
}

// Project the actual opaque strike strip and arrow quads into each eye.
// The strip is drawn later, so even coplanar-looking marks can be covered.
static void checkStrikeClearance(const Scene& scene, size_t badge, Mode mode)
{
    for (size_t i = badge+24; i+5 < scene.vertices.size(); i += 6)
    {
        const auto& a = scene.vertices[i];
        const auto& b = scene.vertices[i+1];
        if (a.a != 255 || a.r != 238 || a.g != 253 || a.b != 255 ||
            std::abs(b.position.x-a.position.x-0.96f) > 0.00001f) continue;
        for (float eye : {-0.035f,0.035f})
        {
            auto project = [eye](Point p) -> Point { return {(p.x-eye)/-p.z,p.y/-p.z,0}; };
            const auto low = project(a.position), high = project(scene.vertices[i+2].position);
            for (size_t j = badge+12; j < badge+24; ++j)
            {
                const auto v = project(scene.vertices[j].position);
                if (v.x < low.x || v.x > project(b.position).x) continue;
                require(mode == Mode::Arc ? v.y > high.y : v.y < low.y,
                        "both eyes see the entire capture arrow clear of the strike line");
            }
        }
        return;
    }
    require(false,"expected a rendered strike line after the laser badges");
}

// Read the arrow tips on the strike plane. A proximity halo alone must
// never produce a capture diamond, including the first frame after release.
static std::array<int,2> captureDirections(const Game& game)
{
    Scene scene;
    scene.draw(game);
    std::array<int,2> direction{};
    const float z = TrackLayout(game).deck(0,0).z;
    for (size_t i = 0; i+23 < scene.vertices.size(); i += 6)
    {
        const auto& a = scene.vertices[i];
        const auto& b = scene.vertices[i+1];
        const auto& c = scene.vertices[i+2];
        if (a.position.z != z || c.position.z != z || a.position.y != c.position.y ||
            b.position.y <= a.position.y || c.position.x-a.position.x < 0.03f ||
            (a.r != 84 && a.r != 255)) continue;
        const int h = a.r == 84 ? 0 : 1;
        require(!direction[h],"one compact capture badge per hand");
        const float center = (a.position.x+c.position.x)/2;
        const auto& tip = scene.vertices[i+14];
        require(tip.position.z == z && tip.r == 238 && tip.position.x > a.position.x &&
                tip.position.x < c.position.x,"contrasting arrow stays inside the capture diamond");
        checkStrikeClearance(scene,i,game.settings.mode);
        direction[h] = tip.position.x > center ? 1 : -1;
    }
    return direction;
}

static int assistRun(const Chart& chart, Mode mode, int cm)
{
    Game game(chart);
    game.settings.arcade = false;
    game.settings.assist = 50;
    for (int i = 0; i < std::abs(cm)/5; ++i)
        game.settings.adjustLaserHeight(cm < 0 ? -1 : 1);
    startFull(game,mode);
    Input in = rest();
    in.frameSeconds = 0.01f;
    in.hands[0].y -= 0.2f;
    for (int i = 0; i < 1800; ++i) game.update(in,i/100.f);

    // Elise's first ribbon reverses at 19 s. Keep the measured pose
    // separate from the chart target and sample at a fixed 100 Hz.
    int frame = 0;
    auto follow = [&](int through, float gap)
    {
        while (frame <= through)
        {
            const float t = 18.f + frame++/100.f;
            const float target = laserAt(chart,0,t);
            const float x = target-gap;
            if (mode == Mode::Arc)
            {
                in.hands[0].x = game.centers[0].x + reach*x;
                in.hands[0].y = game.centers[0].y + heightAt(target);
            }
            else in.aim[0] = {LaneRadius*x,StrikeY+cm/100.f,StrikeZ};
            game.update(in,t);
        }
    };
    follow(0,0.31f);
    require(!game.onPath[0] && game.proximity[0] > 0 && !captureDirections(game)[0],
            "ordinary near miss glows without showing capture");
    follow(1,0.28f);
    require(game.onPath[0] && game.pulse[0] > 0 &&
            std::abs(game.lasers[0]-laserAt(chart,0,game.time)) < 0.02f,
            "stronger capture snaps to the current ribbon immediately");
    follow(75,0.37f);
    require(game.onPath[0] && game.score.perfect > 0 && game.score.points > 0,
            "assisted laser contact earns real scoring judgments");
    const int beforeTurn = game.score.perfect;
    follow(89,0.95f);
    require(!game.onPath[0] && game.proximity[0] == 0,"moving away cancels contact and glow");
    follow(90,0.305f);
    require(!game.onPath[0],"no early bonus at the 100 ms boundary");
    follow(91,0.305f);
    require(game.onPath[0],"early turn margin begins inside 100 ms");
    follow(94,0.95f);
    follow(95,0.34f);
    require(game.onPath[0],"early reversal captures outside the ordinary radius");
    follow(99,0.43f);
    require(captureDirections(game)[0] == 1,"retained contact points right approaching the turn");
    follow(100,0.43f);
    require(game.onPath[0] && captureDirections(game)[0] == -1,
            "turn forgiveness retains contact and flips the arrow at the node");
    follow(101,0.50f);
    require(!game.onPath[0] && game.proximity[0] > 0 && !captureDirections(game)[0],
            "release removes the badge immediately even inside the glow radius");
    follow(104,0.41f);
    require(!game.onPath[0] && game.proximity[0] > 0,"near miss cannot acquire beyond turn radius");
    follow(105,0.34f);
    require(game.onPath[0],"late reversal receives the same capture margin");
    follow(109,0.95f);
    follow(110,0.305f);
    require(!game.onPath[0],"no late bonus at the 100 ms boundary");
    follow(111,0.28f);
    follow(150,0.37f);
    require(game.onPath[0] && game.score.perfect > beforeTurn,
            "reacquired laser earns judgments after the turn");
    const int points = game.score.points;
    const int misses = game.score.miss;
    follow(195,0.95f);
    require(!game.onPath[0] && game.score.miss > misses,
            "pulling away stops assisted scoring and incurs misses");
    return points;
}

static void extendedArcVisibility(const Chart& chart)
{
    Game game(chart);
    game.settings.arcade = false;
    game.settings.assist = 50;
    startFull(game,Mode::Arc);
    auto in = rest();
    in.frameSeconds = 1.f/90;
    for (auto& hand : in.hands) { hand.z = -0.75f; hand.y = -0.40f; }
    in.center = true;
    game.update(in,0);
    in.center = false;
    // Follow the first ribbon from the low center through the raised turn
    // and back. The old badge crossed the line partway up each slope.
    for (int frame = 1; frame < 20*90; ++frame)
    {
        const float t = frame/90.f;
        if (t >= 18)
        {
            const float x = laserAt(chart,0,t);
            in.hands[0].x = game.centers[0].x+reach*x;
            in.hands[0].y = game.centers[0].y+heightAt(x);
        }
        game.update(in,t);
        if (t >= 18) require(captureDirections(game)[0] == (t < 19 ? 1 : -1),
                             "extended Arc arrow stays visible through reversal");
    }
}

static void pairedCaptureTests(const Chart& chart, Mode mode)
{
    Game game(chart);
    game.settings.arcade = false;
    game.settings.assist = 50;
    startFull(game,mode);
    auto in = rest();
    for (int i = 0; i < 42*72; ++i) game.update(in,i/72.f);
    for (int frame = 0; frame < 4; ++frame)
    {
        const float t = 42+frame/72.f;
        for (int h = 0; h < 2; ++h)
        {
            const float x = laserAt(chart,h,t);
            const float gap = frame == h+1 ? 0.45f : 0.f;
            if (mode == Mode::Point) in.aim[h] = {LaneRadius*(x+gap),StrikeY,StrikeZ};
            else
            {
                in.hands[h].x = game.centers[h].x + reach*(x+gap);
                in.hands[h].y = game.centers[h].y + heightAt(x);
            }
        }
        game.update(in,t);
        const auto arrows = captureDirections(game);
        require(arrows[0] == (frame == 1 ? 0 : -1) && arrows[1] == (frame == 2 ? 0 : 1),
                "crossing ribbons show independent captures, releases and reacquisitions");
    }
}

static void turnAssistTests(const Chart& chart)
{
    extendedArcVisibility(chart);
    pairedCaptureTests(chart,Mode::Arc);
    pairedCaptureTests(chart,Mode::Point);
    assistRun(chart,Mode::Arc,0);
    const int baseline = assistRun(chart,Mode::Point,0);
    for (int cm : {-15,-10,-5,5,10,15})
        require(assistRun(chart,Mode::Point,cm) == baseline,
                "assisted Point scoring is independent of laser height");

    // A separate chart keeps the parsed playback and targeting geometry in sync.
    // Its second measure contains 125 ms reversals, a gap and a hand change.
    std::string source = "title=Turns\nt=120\no=0\n--\n1000|00|--\n--\n";
    for (const char* lasers : {"P-","U-","P-","U-","P-","--","P-","UU",
                               "-P","--","--","--","--","--","--","--"})
        source += std::string("0000|00|") + lasers + "\n";
    source += "--\n";
    for (int i = 0; i < 23; ++i) source += "0000|00|--\n--\n";
    const auto turns = parseChart(source,"turns");
    Game game(turns);
    game.settings.arcade = false;
    game.settings.assist = 50;
    startFull(game,Mode::Point);
    Input in = rest();
    in.frameSeconds = 0.005f;
    for (int i = 0; i < 400; ++i) game.update(in,i/200.f);
    int frame = 400;
    auto probe = [&](int through, int hand, float gap)
    {
        while (frame < through)
        {
            in.aim = {};
            game.update(in,frame++/200.f);
        }
        const float t = frame++/200.f;
        in.aim = {};
        in.aim[hand] = {LaneRadius*(laserAt(turns,hand,t)-gap),StrikeY,StrikeZ};
        game.update(in,t);
        return game.onPath[hand];
    };
    require(probe(420,0,0.36f) && captureDirections(game)[0] == 1,"capture before the first rapid reversal");
    for (int i = 421; i <= 424; ++i)
        require(probe(i,0,0.43f),"retain continuous contact approaching the rapid reversal");
    require(!probe(425,0,0.49f) && !captureDirections(game)[0],"rapid reversal cannot retain a distant hand");
    require(probe(444,0,0.35f) && captureDirections(game)[0] == -1,
            "nearest upcoming reversal supplies the margin and reacquisition points left");
    require(probe(456,0,0.35f),"nearest preceding reversal supplies the margin");
    require(!probe(462,0,0.36f),"overlapping reversal windows do not stack");
    require(probe(475,0,0.39f),"rapid reversal retains its own capture window");
    require(!probe(552,0,0.34f),"a disconnected earlier segment grants no bonus");
    require(!probe(572,0,0.34f),"an upcoming opposite-hand turn grants no bonus");
    require(!probe(578,1,0.34f),"a preceding opposite-hand turn grants no bonus");

    // At 2.29 s the matching swipe alone reaches about 0.558. Adding the
    // nearby reversal bonus would incorrectly capture the 0.59 near miss.
    swipeTest(turns,100,0,2.29f,1,true,0.53f);
    swipeTest(turns,100,0,2.29f,1,false,0.59f);
}

static void arcadeToggle(int hz)
{
    Game game(Chart{});
    Scene scene;
    scene.advance.fill(36);
    require(game.settings.arcade && game.settings.mode==Mode::Dial && game.settings.assist==100,
            "new profiles start in Arcade with Dial and full assistance");
    game.settings.arcade=false;
    const int row=Game::ArcadeRow;
    require(game.rowX(row)==Game::HomeLogoX && game.rowY(row)<-0.30f,"checkbox below the logo");
    for (bool target : {true,false})
    {
        if (target) aim(game,row,game.rowX(row));
        else step(game);
        require(game.settings.arcade==target && game.arcadeVisible()!=target && !game.blackout(),
                "checkbox updates before the outgoing view fades");
        auto held=game.input;
        held.frameSeconds=1.f/hz;
        bool black=false;
        int frames=0;
        while (++frames<hz)
        {
            game.update(held,0);
            const auto alpha=game.blackout();
            if (game.arcadeVisible()==target && !black)
            {
                scene.draw(game);
                const auto& overlay=scene.vertices.back();
                require(alpha==255 && overlay.finish==Finish::Blackout && overlay.a==255,
                        "both eyes fully covered on room change");
                black=true;
            }
            if (black && !alpha) break;
        }
        require(black && frames>hz*0.47f && frames<hz*0.60f && game.page==Page::Home &&
                game.settings.arcade==target,"fade completes once per held input");
        game.update(rest(),0);
    }
    auto stick=rest();
    stick.horizontal=1;
    game.update(stick,0);
    require(game.selected==0,"right returns to Play");
    stick.horizontal=-1;
    game.update(stick,0);
    require(game.selected==row,"left selects Arcade");
}

static void opticalDeckTests(const Chart& chart)
{
    Game game(chart);
    startFull(game,Mode::Dial);
    Input hands = rest();
    hands.optical = {true,true};
    auto at = [](int lane, float height) {
        const auto key = ArcadeDeck::key(lane);
        return Point{key.x,ArcadeDeck::Top+height,key.z};
    };
    auto& index = hands.fingers[0][1].tip;
    auto& thumb = hands.fingers[1][0].tip;
    index = at(0,.035f);
    game.update(hands,1.98f);
    index = at(0,-.028f);
    game.update(hands,2);
    require(game.buttons[0] && game.score.perfect == 1 && game.keyTravel[0] == 1,
            "a fast fingertip strike reaches USC and depresses the matching key");
    index = at(0,.009f);
    game.update(hands,2.01f);
    require(game.buttons[0],"small depth jitter keeps a hold");
    index = at(1,-.004f);
    game.update(hands,2.02f);
    require(!game.buttons[0] && !game.buttons[1],"dragging below the deck cannot play the next lane");
    index = at(1,.025f);
    thumb = at(5,.025f);
    game.update(hands,2.03f);
    index = at(1,0);
    thumb = at(5,0);
    game.update(hands,2.04f);
    require(game.buttons[1] && game.buttons[5],"two hands can chord BT and FX");
    index.reset();
    game.update(hands,2.05f);
    index = at(1,0);
    game.update(hands,2.06f);
    require(!game.buttons[1] && game.buttons[5],"reacquiring a finger below a key cannot retrigger it");
    index = at(1,.04f);
    game.update(hands,2.061f);
    index = at(1,0);
    hands.fingers[0][1].inferred = true;
    game.update(hands,2.062f);
    require(!game.buttons[1],"inferred joint positions are display only");
    hands.fingers[0][1].inferred = false;
    game.update(hands,2.063f);
    require(!game.buttons[1],"returning to tracked status requires a new stroke");
    index = at(ArcadeDeck::Pause,.03f);
    game.update(hands,2.07f);
    index = at(ArcadeDeck::Pause,0);
    game.update(hands,2.08f);
    require(game.page == Page::Paused,"amber key pauses");

    Game shifted(chart);
    shifted.settings.deckCm=25;
    shifted.settings.deckHeightCm=8;
    startFull(shifted,Mode::Dial);
    index=at(0,.03f);
    index->z+=shifted.settings.deckOffset();
    index->y+=shifted.settings.elevation();
    shifted.update(hands,1.98f);
    index->y=ArcadeDeck::Top+shifted.settings.elevation()+.009f;
    shifted.update(hands,2);
    require(shifted.buttons[0],"contact at the visible fingertip on a closer deck");
    shifted.settings.fingerPresses=false;
    shifted.update(hands,2.01f);
    require(!shifted.buttons[0],"disabled fingers leave no held button");

    for (auto mode : {Mode::Dial,Mode::Knob})
    {
        Game deck(chart);
        deck.settings.deckCm=27;
        deck.settings.deckHeightCm=6;
        startFull(deck,mode);
        auto grip=rest();
        grip.optical={true,true};
        auto turn=[&](int h,float angle) {
            auto p=ArcadeDeck::knob(h);
            p.y+=deck.settings.elevation();
            p.z+=deck.settings.deckOffset();
            grip.hands[h]=p;
            for (int i=0;i<2;++i)
            {
                const float radius=i ? .041f : -.041f;
                grip.fingers[h][i].tip=Point{p.x+radius*std::cos(angle),p.y,p.z+radius*std::sin(angle)};
            }
        };
        turn(0,3.10f);
        turn(1,0);
        deck.update(grip,.5f);
        require(!deck.movement[0] && !deck.movement[1],"grabbing does not steer");
        turn(0,-2.90f);
        turn(1,-.24f);
        deck.update(grip,.51f);
        require(deck.movement[0]>.15f && deck.movement[1]<-.15f && deck.buttons==Input{}.down,
                "both optical grips turn across the seam without pressing keys");
        require(std::abs(deck.dialAngle(0)-.283f)<.04f,"cap tracks the hand angle independently of sensitivity");
        grip.fingers[0][0].tip.reset();
        turn(1,0);
        deck.update(grip,.52f);
        require(!deck.movement[0] && deck.movement[1]>0,"switch to one fingertip without jumping");
        turn(0,-2.65f);
        grip.fingers[0][0].tip.reset();
        deck.update(grip,.53f);
        require(deck.movement[0]>0,"dragging the rim turns the encoder");
        grip.fingers={};
        grip.grips[0]=yaw(-20);
        deck.update(grip,.54f);
        require(!deck.movement[0] && !deck.input.contact[0].fingers,"lifting releases the knob without reversing");
        turn(0,1);
        deck.update(grip,.55f);
        require(!deck.movement[0],"regrip at a different angle");
    }

    Input raised = rest(), chord = rest();
    raised.optical = chord.optical = {true,true};
    for (int lane=0; lane<6; ++lane)
    {
        raised.fingers[lane/3][lane%3].tip = at(lane,.03f);
        chord.fingers[lane/3][lane%3].tip = at(lane,0);
    }
    Scene scene;
    Game preview(chart);
    scene.draw(preview);
    const auto background = scene.vertices.size();
    preview.input = raised;
    scene.draw(preview);
    require(scene.vertices.size()>background && std::all_of(scene.vertices.begin()+background,scene.vertices.end(),
            [](const auto& v){return std::isfinite(v.position.x+v.position.y+v.position.z);}),
            "optical gloves render even with missing intermediate joints");
    raised.pressDeck({});
    chord.pressDeck(raised);
    require(std::all_of(chord.down.begin(),chord.down.end(),[](bool down){return down;}),
            "all six key centres accept independent fingers across the deck");
    Game immersive(chart);
    immersive.settings.arcade = false;
    startFull(immersive,Mode::Dial);
    immersive.update(raised,0);
    chord.down = {};
    immersive.update(chord,.02f);
    require(immersive.buttons == Input{}.down,"immersive play has no invisible deck");
}

static void cabinetTests(const Chart& chart)
{
    Game game(chart);
    aim(game,2);
    game.settings.arcade=false;
    aim(game,7);
    require(game.page == Page::Cabinet,"display settings reachable");
    aim(game,0);
    for (int i=0;i<45;++i) game.update(rest(),0);
    const auto before = TrackLayout(game);
    aim(game,1);
    require(game.settings.arcade && game.settings.tilt == 2,"display controls");
    const auto after = TrackLayout(game);
    require(before.deck(0,0).y == after.deck(0,0).y && before.deck(0,0).z == after.deck(0,0).z &&
            after.deck(0,game.ahead()).y > before.deck(0,game.ahead()).y,"tilt pivots at strike");
    aim(game,2,-0.35f);
    require(game.settings.screenCm==72,"select a closer cabinet screen");
    aim(game,3);
    require(!game.enabled(4) && game.choices()[4].find("System")!=std::string::npos,
            "no refresh control without runtime support");
    game.setRefreshRates({120,60,80,72,90,90,144});
    require(game.enabled(4) && game.settings.refreshHz==0,"display starts at Auto");
    game.activeHz=72;
    for (int rate : {72,80,90,120,120})
    {
        aim(game,4);
        require(game.settings.refreshHz==rate && game.activeHz==72,
                "choose supported game rates in order without assuming an immediate switch");
    }
    aim(game,4,-.35f);
    require(game.settings.refreshHz==90,"lower the requested refresh rate");
    std::stringstream stored;
    game.settings.save(stored);
    Settings loaded;
    loaded.load(stored);
    require(loaded.arcade && loaded.tilt == 2 && loaded.screenCm==72 && loaded.chainHeight==1 &&
            loaded.refreshHz==90,"display settings persist");
    game.setRefreshRates({72,120});
    require(game.settings.refreshHz==0,"unsupported saved rate falls back to Auto");
    aim(game,4);
    aim(game,4,-.35f);
    require(game.settings.refreshHz==0,"return to system rate");
    Input ray;
    ray.grips[0]=yaw(15);
    const float originX=MonitorScale*LaneRadius+loaded.monitorZ()*std::tan(15.f*3.14159265f/180.f);
    ray.setAim(0,{originX,MonitorStrike,0},{},loaded.monitorZ());
    require(std::abs(ray.aim[0].x-LaneRadius)<0.0001f && ray.aim[0].y == StrikeY,
            "Point maps a cabinet hit back to the judge plane");
    for (float v : chart.radar) require(v>=0 && v<=1,"six normalized radar axes");
    require(chart.radar[2]>0 && chart.radar[3]>0 && chart.radar[4]==0,"opposite-side BTs require no hand trip");

    aim(game,5,-.3f);
    require(game.settings.deckCm==35,"bring the buttons closer independently");
    aim(game,6);
    require(game.settings.deckHeightCm==2,"raise the deck");
    aim(game,7);
    require(!game.settings.rolls,"disable laser roll separately from track tilt");
    aim(game,8);
    aim(game,8);
    aim(game,5);
    require(!game.settings.fingerPresses,"optical strikes can be disabled");
    aim(game,5);
    require(game.page == Page::Controller,"input settings reachable");
    aim(game,2);
    aim(game,3);
    aim(game,4);
    auto& pad = game.gamepad;
    require(pad.learning(),"gamepad setup");
    game.settings.adjustLaserHeight(-1);
    std::stringstream prefs;
    game.saveSettings(prefs);
    Game restored(chart);
    restored.loadSettings(prefs);
    require(restored.settings.analogSensitivity==105 && restored.settings.analogDeadZone==1 &&
            !restored.usingPad(),"analog settings persist separately from Android device IDs");
    require(!restored.settings.rolls && restored.settings.laserHeightCm()==-5,"roll and Point height survive updates");
    auto old=prefs.str();
    old.erase(old.find(" hs ")+3);
    std::istringstream previous(old+"\nfavorite saved\n"+chart.id+" 450\n");
    Game upgraded(chart);
    upgraded.loadSettings(previous);
    require(upgraded.settings.rolls && upgraded.settings.deckHeightCm==2 && upgraded.favorites.count("saved") &&
            upgraded.noteSpeed()==450,"read earlier settings with no roll or Point height fields");
    step(game,0,true);
    require(!pad.learning() && !pad.active() && game.page == Page::Controller,"cancel setup");
    aim(game,4);
    for (int i=0;i<7;++i)
    {
        pad.key(12,96+i,true);
        pad.key(12,96+i,false);
    }
    Gamepad::Axes sample{};
    sample[11]=0.74f;
    pad.motion(12,sample);
    sample[11]=0.96f;
    pad.motion(12,sample);
    sample[11]=-0.55f;
    pad.motion(12,sample);
    require(pad.learning(),"same axis cannot bind twice");
    sample[13]=-0.96f;
    pad.motion(12,sample);
    require(pad.active() && !pad.key(11,96,true),"ignore other input devices");
    game.update(rest(),0);
    require(game.padButtons() && game.padLasers(),"binding enables both sources");
    aim(game,7);
    require(pad.reversed(1) && !pad.reversed(0),"reverse VOL-R alone");
    std::istringstream profile("42 43 "+game.controllerProfile());
    require(restored.restoreController(profile) && restored.padButtons() && restored.padLasers() &&
            restored.gamepad.reversed(1) && restored.gamepad.knobId()==43 &&
            !restored.gamepad.key(12,96,true) && restored.gamepad.key(42,96,true),
            "restore button and knob bindings with new Android device IDs");
    aim(game,7);
    aim(game,0);
    require(!game.padButtons() && game.padLasers(),"Touch buttons with USB encoders");
    aim(game,1);
    require(!game.usingPad() && pad.active(),"Touch leaves bindings available");
    aim(game,0);
    require(game.padButtons() && !game.padLasers(),"USB buttons with Touch lasers");
    aim(game,1);
    aim(game,4);
    step(game,0,true);
    require(game.padButtons() && game.padLasers(),"cancel rebind retains both sources");
    pad.motion(12,sample);
    sample[11] += 0.10f;
    pad.motion(12,sample);
    game.update(rest(),0);
    require(std::abs(game.movement[0]-0.105f)<0.0001f,"analog multiplier drives preview");
    sample[11] += 0.0005f;
    pad.motion(12,sample);
    game.update(rest(),0);
    require(game.movement[0]==0,"analog dead zone filters jitter");
    auto press = [&](int index) {
        game.update({},0);
        pad.key(12,96+index,true);
        pad.key(12,96+index,false);
        game.update({},0);
    };
    press(4);
    press(4);
    require(game.page == Page::Home,"FX-L backs out");
    press(3);
    require(game.selected == 3,"BT-D scrolls down");
    press(3);
    require(game.selected == Game::ArcadeRow,"gamepad can reach the Arcade checkbox");
    press(3);
    press(6);
    require(game.page == Page::Ready && game.ready(),"pad ready without Touch tracking");
    press(6);
    game.update({},0.1f);
    require(game.page == Page::Playing && game.trackingSettings().mode == Mode::Knob,"START launches once");
    auto hands=rest();
    hands.optical[1]=true;
    auto key=ArcadeDeck::key(5);
    auto& finger=hands.fingers[1][1].tip;
    finger=Point{key.x,ArcadeDeck::Top+game.settings.elevation()+.04f,key.z+game.settings.deckOffset()};
    game.update(hands,.2f);
    finger->y-=.04f;
    game.update(hands,.3f);
    require(game.buttons[5],"USB binding leaves optical cabinet keys playable");
    sample[11]=-0.98f;
    pad.motion(12,sample);
    game.update({},1.8f);
    sample[11]=0.98f;
    sample[13]=0.98f;
    pad.motion(12,sample);
    pad.key(12,96,true);
    pad.key(12,96,false);
    game.update({},2);
    require(!game.pulse[0] && !game.pulse[1],"gamepad hits do not pulse Touch controllers");
    require(game.movement[0]<0 && game.movement[1]>0 && game.score.perfect==1,
            "wrapped encoder signs and sub-frame tap");
    Scene scene;
    scene.advance.fill(36);
    scene.draw(game);

    // The USB tap happened between frames. Its key must reach bottom,
    // release independently of scoring and return to the other keys' height.
    auto leftKeyHeight=[&] {
        for (const auto& v:scene.vertices)
            if (v.finish==Finish::KeyLens && v.position.x<-.09f && v.position.z<-.49f)
                return v.position.y;
        throw std::runtime_error("Missing left BT key");
    };
    const float pressed=leftKeyHeight();
    int glyphs=0;
    for(const auto& v : scene.vertices)
    {
        if (v.u<0 || v.position.y>0.49f || v.position.z!=game.settings.monitorZ()) continue;
        require(std::abs(v.position.x)<0.268f && std::abs(v.position.y)<0.476f,"HUD fits monitor");
        ++glyphs;
    }
    require(glyphs>48,"gameplay HUD projected onto cabinet");
    game.update({},2.01f);
    require(!game.buttons[0] && !game.movement[0] && !game.movement[1],"tap and deltas consumed once");
    scene.draw(game);
    const float returning=leftKeyHeight();
    auto released=rest();
    released.frameSeconds=.08f;
    game.update(released,2.09f);
    scene.draw(game);
    require(pressed<returning && returning<leftKeyHeight() && std::abs(leftKeyHeight()-pressed-.010f)<.00001f,
            "cabinet key springs back through a 10 mm stroke");
    pad.key(12,102,true);
    game.update({},2.1f);
    require(game.page==Page::Playing,"START waits for a possible speed turn");
    sample[11]=-.89f;
    pad.motion(12,sample);
    pad.key(12,102,false);
    game.update({},2.11f);
    require(game.page==Page::Playing && game.noteSpeed()==410 && !game.movement[0] && game.speedFeedback>0,
            "wrapped VOL-L turn with START changes chart speed without moving the laser");
    pad.key(12,102,true);
    pad.key(12,102,false);
    game.update({},2.12f);
    require(game.page==Page::Paused,"START tap pauses");
    game.update({},2.12f);
    sample[13]-=.19f;
    pad.motion(12,sample);
    game.update({},2.12f);
    require(game.selected==1,"VOL-R scrolls down");
    sample[11]=.91f;
    pad.motion(12,sample);
    game.update({},2.12f);
    require(game.selected==0,"VOL-L scrolls up");

    Gamepad keys;
    keys.begin();
    for (int k=0;k<7;++k) keys.key(2,k+28,true,true);
    auto hybrid=keys;
    keys.finishButtons();
    require(keys.active() && !keys.hasKnobs() && keys.key(2,28,true,true) && keys.read().keys[0],
            "keyboard buttons work independently of encoders");
    sample={};
    hybrid.motion(5,sample);
    sample[0]=.3f;
    hybrid.motion(5,sample);
    sample[1]=-.3f;
    hybrid.motion(5,sample);
    hybrid.reverse(1);
    sample[1]=-.1f;
    hybrid.motion(5,sample);
    require(hybrid.hasKnobs() && hybrid.read().turns[1]>0,"reverse a split HID knob without rebinding");
}

static void practiceTests(const Chart& chart,const std::vector<float>& pcm)
{
    Game game(chart);
    step(game);
    aim(game,Game::PracticeRow,game.rowX(Game::PracticeRow));
    require(game.page==Page::Practice,"practice launcher");
    aim(game,0,-0.71f);
    auto in=game.input;
    in.cursor.x=Game::SeekWidth*(16.f/game.lastStart()-0.5f);
    game.update(in,0);
    aim(game,1,-0.69f);
    require(game.practiceStart==16 && game.practiceRate==95,"drag across chart and slow playback");
    std::vector<float> block(9600);
    constexpr auto unit=SampleRate*100u;
    Transport audio{18*unit,16,95,Transport::Preview};
    audio.render(block.data(),4800,pcm);
    require(*std::max_element(block.begin(),block.end())>0.01f && block[2000]==pcm[18*SampleRate+950],
            "seek previews the selected music without the count-in");
    require(std::abs(audio.seconds(800)-(18.f+3800.f/SampleRate))<0.00001f,"output queue corrected at playback rate");
    audio={16*unit,16,95,Transport::Song};
    audio.render(block.data(),4800,pcm);
    require(block[2000]==pcm[950],"practice count-in at seek");
    aim(game,2);
    require(game.page==Page::Playing && game.time==16 && game.playbackRate()==95,"practice position and rate");
    game.update(rest(),17.8f);
    require(!game.score.miss,"skip earlier notes");
    auto pause=rest();
    pause.back=true;
    game.update(pause,18);
    aim(game,1);
    require(game.time==16 && game.playbackRate()==95,"restart at practice position");
    for (int i=0;i<=game.lastStart();++i)
    {
        game.practiceStart=i;
        if (i) aim(game,2);
        for (int frame=i*60;frame<=int(chart.duration*60);++frame)
        {
            game.update(rest(),frame/60.f);
            if (frame==i*60+115) require(!game.score.miss,"no pre-seek penalties");
        }
        require(game.page==Page::Practice && game.scores.empty(),"practice never posts scores");
    }
    step(game,0,true);
    step(game);
    require(game.page==Page::Playing && game.time==0 && game.playbackRate()==100 && !game.practice,
            "normal run restores song time and rate");
}

static void hoverRadar(const Chart& chart)
{
    Game game(chart);
    Scene scene;
    scene.advance.fill(36);
    game.scanComplete({{"Track","Test",4,120,0,0,0,"easy"},{"Track","Test",9,120,0,0,0,"hard"}},0);
    step(game);
    game.update(rest(),0);
    require(game.hoveredRadar() && *game.hoveredRadar()==chart.radar && game.pendingRadar().empty(),
            "bundled radar is ready when Play opens");
    const auto labels=drawText(scene,game);
    for (auto axis:{"NOTES","PEAK","TSUMAMI","ONE-HAND","HAND-TRIP","TRICKY"})
        require(labels.find(axis)!=std::string::npos,"song list draws all six radar axes");

    auto ray=rest();
    ray.pointing=true;
    ray.cursor={game.rowX(SongBrowser::FirstKey),game.rowY(SongBrowser::FirstKey),PanelZ};
    game.update(ray,0);
    require(game.pendingRadar()=="easy" && !game.hoveredRadar() && !game.waiting &&
            game.songRequest.empty() && game.chart.id==chart.id,"hover reads only the highlighted chart");
    step(game,-1);
    const std::string ksh="title=Track\nt=120\n--\n1000|00|--\n0100|00|--\n--\n";
    auto easy=previewRadar(ksh);
    require(easy==parseChart(ksh,"easy",12.f).radar,"trailing audio does not change the preview");
    game.cacheRadar("easy",easy);
    require(!game.hoveredRadar() && game.pendingRadar()=="hard","late reply cannot replace another difficulty");
    game.cacheRadar("hard",std::nullopt);
    require(!game.hoveredRadar() && game.pendingRadar().empty(),"invalid chart does not cause a retry loop");
    step(game,1);
    require(game.hoveredRadar() && *game.hoveredRadar()==easy && game.pendingRadar().empty(),
            "stick navigation restores cached radar");
    aim(game,SongBrowser::Search);
    require(!game.hoveredRadar() && game.pendingRadar().empty(),"keyboard has no background preview");
    step(game,0,true);
    step(game);
    require(game.songRequest=="load" && game.songArgument=="easy","select still loads the chart");
}

static void libraryCollections(const Chart& chart)
{
    Game game(chart);
    std::vector<SongInfo> entries{
        {"夜空のかけら","星野ミナ",12,161,0,0,0,"hard","","extended","yozoranokakera hoshinomina","Pack A","song"},
        {"夜空のかけら","星野ミナ",4,161,0,0,0,"easy","","light","yozoranokakera hoshinomina","Pack A","song"},
        {"Other","Artist",5,140,0,0,0,"other","","","","Pack B","second"}};
    game.scanComplete(entries,0);
    step(game);
    auto& b=game.browser;
    auto click=[&](int key){aim(game,key,game.rowX(key));};
    click(SongBrowser::Folder);
    require(b.choosingFolder && b.count()==4 && !game.hoveredRadar() && game.pendingRadar().empty(),
            "pack list separates built-ins and suspends chart previews");
    step(game,-1);
    step(game,0,true);
    require(!b.choosingFolder && b.index==0 && b.count()==3,"cancel keeps the original selection");
    click(SongBrowser::Folder);
    step(game,-1);
    step(game,-1);
    step(game);
    require(b.folder=="Pack A" && b.count()==1 && b.chartCount()==2 && b.matches[0].id=="easy","stick selects pack");
    step(game);
    require(b.pinned && game.selected==SongBrowser::FirstDifficulty && !game.waiting,"song opens difficulty selection");
    auto in=rest();
    game.update(in,0);
    in.horizontal=1;
    game.update(in,0);
    step(game);
    require(game.selected==SongBrowser::Continue && game.pendingRadar()=="hard" && !game.waiting,
            "choose a chart before loading audio");
    click(SongBrowser::Star);
    require(b.matches[0].favorite && b.difficulty(SongBrowser::FirstDifficulty+1)->favorite && game.favorites.size()==1 &&
            !game.waiting && game.songRequest.empty(),"favorite all difficulties without loading");
    std::stringstream settings;
    game.saveSettings(settings);
    Game restored(chart);
    restored.loadSettings(settings);
    restored.scanComplete(entries,0);
    step(restored);
    require(restored.browser.folder=="Pack A" && restored.browser.matches[0].id=="hard" &&
            !restored.browser.pinned,"restart restores the pack and difficulty without locking the pointer");
    aim(restored,SongBrowser::FavoriteFilter,restored.rowX(SongBrowser::FavoriteFilter));
    require(restored.browser.count()==1 && restored.browser.chartCount()==2 && restored.browser.matches[0].favorite,"favorites survive restart");
    aim(restored,SongBrowser::Result,restored.rowX(SongBrowser::Result));
    aim(restored,SongBrowser::FirstDifficulty+1,restored.rowX(SongBrowser::FirstDifficulty+1));
    step(restored);
    require(restored.songArgument=="hard" && restored.songRequest=="load" &&
            restored.selected==restored.browser.resultKey(),"Continue loads the chosen chart and restores scrolling");
    click(SongBrowser::FavoriteFilter);
    click(SongBrowser::Search);
    for (char c:std::string("YOZORA"))
        for (int i=SongBrowser::FirstKey;i<int(b.keys.size());++i)
            if (b.keys[i].label==std::string(1,c)) { click(i); break; }
    require(b.query=="YOZORA" && b.count()==1 && b.chartCount()==2 && b.matches[0].title=="夜空のかけら","hidden Japanese readings");
    step(game,0,true);
    require(b.matches[0].id=="hard","keep selected difficulty while searching");
    std::stringstream filtered;
    game.saveSettings(filtered);
    Game reopened(chart);
    reopened.loadSettings(filtered);
    reopened.scanComplete(entries,0);
    step(reopened);
    require(reopened.browser.query=="YOZORA" && reopened.browser.favoritesOnly &&
            !reopened.browser.typing && reopened.browser.matches.at(0).id=="hard",
            "restore the filtered list without reopening the keyboard");
    SongBrowser changed;
    changed.open({entries.back()},reopened.browser.position());
    require(changed.count()==1 && changed.index==0 && changed.matches.front().id=="other",
            "a removed pack and stale filters never strand the player in an empty list");
    click(SongBrowser::Star);
    require(!b.count() && game.favorites.empty() && game.selected==SongBrowser::FavoriteFilter,
            "removing the last favorite leaves focus on a valid key");
    click(SongBrowser::Clear);
    require(b.folder.empty() && !b.favoritesOnly && b.query.empty() && b.count()==3,"clear all library filters");
    click(SongBrowser::FirstKey+1);
    auto ray=rest();
    ray.pointing=true;
    ray.cursor={game.rowX(SongBrowser::Result),game.rowY(SongBrowser::Result),PanelZ};
    game.update(ray,0);
    require(b.pinned && b.matches[b.index].id=="hard","crossing another row keeps the selected song");
    click(SongBrowser::Filters);
    click(SongBrowser::Level);
    require(b.filtering && b.count()==3 && b.matches.back().id=="easy","level filter leaves only matching charts");
    step(game,0,true);
    require(!b.filtering && game.page==Page::Browser,"Back dismisses the filter pane");
    for (int i=0;i<4;++i)
    {
        auto extra=entries[0];
        extra.id=std::to_string(i);
        extra.level=14+i;
        entries.push_back(extra);
    }
    SongBrowser many;
    many.open(entries,{"3"});
    many.select(1);
    require(many.chartCount()==6 && many.difficulty(many.difficultyKey())->id=="3","restore a chart past the first page");
    many.chooseDifficulty(SongBrowser::FirstDifficulty+SongBrowser::Slots-1);
    many.chooseDifficulty(SongBrowser::FirstDifficulty);
    require(many.matches[1].id=="easy","More cycles to the lowest level");
}

static void scrollLibrary(const Chart& chart)
{
    Game game(chart);
    for (int i=0;i<8;++i)
        game.included.push_back({"Track "+std::to_string(i),"Test",4,120,0,0,0,std::to_string(i),{}});
    step(game);
    auto& list=game.browser;
    require(game.page==Page::Browser && !list.typing && list.index==0,"Play starts on the current chart");
    for (int i=1;i<=7;++i)
    {
        game.update(rest(),0);
        auto in=rest();
        in.rightScroll=-1;
        game.update(in,0);
        require(list.index==i && list.resultIndex(game.selected)==i && game.cue==MenuCue::Move,
                "right stick scrolls beyond the visible rows with one sound per change");
    }
    aim(game,SongBrowser::Search);
    require(list.typing,"Search opens the keyboard");
    aim(game,SongBrowser::Back,game.rowX(SongBrowser::Back));
    require(!list.typing && list.index==7 && list.resultIndex(game.selected)==7,"Done preserves selection");
    std::stringstream prefs;
    game.saveSettings(prefs);
    Game restarted(chart);
    restarted.loadSettings(prefs);
    restarted.included=game.included;
    restarted.waiting=true;
    step(restarted);
    restarted.scanComplete({{"Earlier","Test",4,120,0,0,0,"new"}},0);
    const auto& resumed=restarted.browser;
    require(resumed.index==8 && resumed.top==5 && resumed.resultIndex(restarted.selected)==8 &&
            resumed.matches[8].id==list.matches[7].id,"startup scan restores the chart across an insertion");
    for (int i=0;i<7;++i) step(game,1);
    step(game);
    require(game.page==Page::Ready,"selected song opens setup");
    step(game,0,true);
    require(game.page==Page::Browser && !list.typing,"Back returns to song list");
    step(game,0,true);
    require(game.page==Page::Home,"Back from song list returns home");
}

static void japaneseTitles(const Chart& elise)
{
    std::string title;
    for (int i=0;i<127;++i) title+="夜";
    title+="𠮟";
    auto jp=parseChart("title="+title+"!\nartist=星野 / Mix\nt=120\n--\n1000|00|--\n--\n","jp",6);
    require(jp.song.title==title && jp.song.artist=="星野 / Mix","KSH preserves 128 complete Unicode characters");

    Scene scene;
    std::vector<uint8_t> header(Scene::FontHeader);
    std::fill_n(header.begin(),192,36);
    int slot=48;
    for (uint32_t cp:{U'夜',U'空',U'𠮟'})
    {
        auto entry=header.data()+192+slot++*4;
        entry[0]=cp>>16;
        entry[1]=cp>>8;
        entry[2]=cp;
        entry[3]=52;
    }
    scene.loadFont(header.data());
    Game game(elise);
    game.scanComplete({{"夜空 / 𠮟","Test",4,120,0,0,0,"jp"}},0);
    step(game);
    game.update(rest(),0);
    scene.draw(game);
    for (int cell=48;cell<51;++cell)
        require(std::any_of(scene.vertices.begin(),scene.vertices.end(),[cell](const Vertex& v){
            return std::abs(v.u*Scene::AtlasSize-(cell*32+1))<.01f && std::abs(v.v*Scene::AtlasSize-1)<.01f;
        }),"song list draws the Japanese glyph from its atlas cell");
}

static void libraryTests(const Chart& elise)
{
    const std::string id(64,'a');
    const auto chord=parseChart("t=120\n--\n1111|20|--\n1111|02|--\n--\n",id,6);
    require(chord.notes.size()==10,"both FX chips and all eight BT chips survive");
    for (const auto& note:chord.notes)
    {
        const int side=note.start==CountInDuration ? 0 : 1;
        require(note.overFx==(note.lane/2==side),"only BT chips over the simultaneous FX narrow");
    }
    const auto shortSong=parseChart("title=Short\nt=180.5\no=125\n--\n1000|00|--\n0100|00|--\n--\n",id,5.5f);
    require(shortSong.notes.size()==2 && std::abs(shortSong.notes[0].start-2.125f)<.001f &&
            std::abs(shortSong.notes[1].start-2.79f)<.002f,"fractional BPM and audio offset");
    const auto meter=parseChart("t=90-180\n--\nbeat=3/4\n1000|00|--\n--\nt=180\n0010|00|--\n--\n",id,6);
    require(meter.notes.size()==2 && meter.notes[1].start==4 && meter.bpmAt(4)==180,
            "meter and BPM range headers preserve the second downbeat");
    for (const auto& invalid:{"t=0","t=nan","t=inf","t=2e5","t=123\no=5000"})
    {
        bool rejected=false;
        try { parseChart(std::string(invalid)+"\n--\n1000|00|--\n--\n",id,4); }
        catch (const std::exception&) { rejected=true; }
        require(rejected,"invalid timing or note after recording");
    }
    // The next red chain begins on the opposite edge, still within USC's
    // lookahead for the preceding chain. No encoder turn is required to enter.
    const auto restart=parseChart("t=120\n--\n0000|00|-o\n0000|00|-o\n0000|00|--\n0000|00|-0\n"
                                  "0000|00|-:\n0000|00|-P\n0000|00|--\n0000|00|--\n--\n",id,6);
    auto bank=[&](const std::string& tilt,bool enabled) {
        const auto chart=parseChart("t=120\n--\ntilt="+tilt+"\n0000|00|-0\n0000|00|-5\n0000|00|--\n0000|00|--\n--\n",id,6);
        Game demo(chart);
        demo.settings.rolls=enabled;
        startFull(demo,Mode::Dial);
        for (int i=0;i<=235;++i) demo.update(rest(),i*.01f);
        return demo.roll;
    };
    require(bank("normal",true)>.03f,"a right laser banks the field");
    require(bank("normal",false)==0 && bank("zero",true)==0,"player and chart can disable roll");
    require(bank("1",true)<0,"manual tilt overrides the laser");
    Game encoder(restart);
    startFull(encoder,Mode::Knob);
    for (int i=0;i<=275;++i) encoder.update(rest(),i*.01f);
    require(encoder.lasers[1]<-.99f && encoder.onPath[1],"red encoder starts at the left edge of a new chain");
    Game game(elise);
    aim(game,Game::GetSongsRow,game.rowX(Game::GetSongsRow));
    require(game.page==Page::GetSongs,"Get Songs on Home");
    require(game.choices().size()==4 && game.choices()[0]=="Import files","local import is the first action");
    aim(game,0);
    require(game.waiting && game.songRequest=="pick","open the document picker");
    game.scanComplete({shortSong.song},0);
    require(game.page==Page::GetSongs && !game.waiting,"installed songs available immediately");
    aim(game,2);
    require(game.browser.matches.size()==2,"installed chart and default song");
    require(!game.browser.typing && game.browser.keys[SongBrowser::Search].label=="Search","list opens before keyboard");
    step(game,-1);
    require(game.browser.index==1,"thumbstick scrolls the song list");
    step(game);
    require(game.songRequest=="load" && game.songArgument==id && !game.waiting && game.loadingId==id,
            "selected local chart requests audio without locking the list");
    auto drift=rest();
    drift.pointing=true;
    drift.cursor={game.rowX(SongBrowser::Result),game.rowY(SongBrowser::Result),PanelZ};
    game.update(drift,0);
    require(game.browser.index==1 && game.loadingId==id && game.songRequest=="load",
            "hovering another song does not cancel a confirmed load");
    drift.down[Input::RightTrigger]=true;
    game.update(drift,0);
    require(game.page==Page::Ready && game.loadingId.empty(),"explicit click replaces pending song");
    step(game,0,true);
    step(game,-1);
    step(game);
    require(game.loadingId==id,"request again from song select");
    Scene covers;
    covers.jackets[id]=5;
    covers.draw(game);
    require(std::count_if(covers.vertices.begin(),covers.vertices.end(),[](const Vertex& v){
        return v.finish==Finish::Jacket && v.u>.25f && v.u<.5f && v.v>.25f && v.v<.5f;
    })==12,"selected jacket and thumbnail share an inset atlas tile");
    step(game,1);
    require(game.browser.index==0 && game.loadingId.empty() && game.songRequest.empty(),
            "scrolling cancels pending chart without waiting for the decoder");
    step(game,-1);
    step(game);
    require(game.loadingId==id,"a cancelled chart can be selected again");
    game.chooseChart(shortSong);
    for (std::string name:{"Short","Switchyard","Undertow"})
    {
        if (name!="Short")
        {
            std::ifstream file(name+".ksh");
            std::ifstream audio(name+".pcm",std::ios::binary);
            std::string pcm(std::istreambuf_iterator<char>(audio),{});
            float duration=CountInDuration+pcm.size()/(2.f*SampleRate);
            const std::string ksh(std::istreambuf_iterator<char>(file),{});
            auto chart=parseChart(ksh,name,duration);
            require(previewRadar(ksh)==chart.radar,"bundled preview agrees with chart setup");
            require(chart.notes.back().start>60 && chart.sweeps.size()>20 && chart.notes.size()>100,
                    "both full-length songs retain notes and lasers past the old boundary");
            auto samples=prepareTrack(pcm,duration);
            require(samples.size()==pcm.size()/2+3*SampleRate,"recording keeps its fractional final second");
            if (name=="Undertow")
                require(chart.bpmAt(41.99f)==96 && chart.bpmAt(42.01f)==144 && chart.bpmAt(69)==96,
                        "tempo switches after 16 and 32 measures");
            else require(chart.bpmAt(2)==174,"fast chart tempo");
            game.chooseChart(std::move(chart));
        }
        require(game.scores.empty() && game.settings.best==0,"fresh local scores per song");
        step(game);
        require(game.page==Page::Playing,"selected chart starts");
        for (int frame=0;frame<90*(game.chart.duration+1) && game.page==Page::Playing;++frame)
        {
            float t=frame/90.f;
            Input input=rest();
            for (const auto& n:game.chart.notes)
                if (n.start<=t && t<std::max(n.end,n.start+.03f)) input.down[n.lane]=true;
            game.update(input,t);
        }
        require(game.page==Page::Results && game.scores.size()==1 && game.scores.back().chartId==game.chart.id &&
                game.score.perfect>0 && game.time>=game.chart.duration,"play through last sample and save score");
    }
    game.chooseChart(shortSong);
    require(game.scores.size()==1 && game.scores.front().chartId==id && game.settings.best>0,
            "returning to a chart restores its best");
    std::stringstream scores;
    game.scores.front().write(scores);
    Game restored(elise);
    restored.loadScores(scores);
    restored.chooseChart(shortSong);
    require(restored.scores.size()==1 && restored.settings.best==game.settings.best,"saved chart score survives restart");
}

int main()
{
    std::ifstream song("Elise.ksh");
    auto chart = parseChart(std::string(std::istreambuf_iterator<char>(song),{}),bundledChartId);
    for (int hz : {72,90,120})
    {
        stickNavigation(hz);
        arcadeToggle(hz);
        menuFeedback(hz);
        centerTests(chart,hz);
    }
    hoverRadar(chart);
    libraryCollections(chart);
    scrollLibrary(chart);
    japaneseTitles(chart);
    libraryTests(chart);
    menuComfortTests(chart);
    menuSounds(chart);
    cabinetTests(chart);
    opticalDeckTests(chart);
    songSelect(chart);
    searchAndFeedback(chart);
    speedMenu(chart);
    menuFocus(chart);
    playableTutorial(chart);
    localScores(chart);
    modeSelectionTests(chart);
    knobRecovery(chart);
    for (Mode mode : {Mode::Wrist,Mode::Dial,Mode::Arc,Mode::Point,Mode::Knob})
        trackingRecovery(chart,mode);
    analogRelease(chart);
    judgmentSplits(chart);
    hudTests(chart);
    for (Mode mode : {Mode::Wrist,Mode::Dial,Mode::Arc,Mode::Point,Mode::Knob})
        trackingExits(chart,mode);
    turnAssistTests(chart);
    std::cout << chart.notes.size() << " notes " << chart.sweeps.size() << " segments\n";
    require(chart.duration == 50 && chart.notes.front().start == 2 &&
            chart.sweeps.front().start == 18,"opening buttons precede lasers");
    for (int lane = 0; lane < 6; ++lane)
        require(std::any_of(chart.notes.begin(),chart.notes.end(),[&](Note n) {
            return n.lane == lane && n.end > n.start;
        }),"all lanes have holds");
    for (int h = 0; h < 2; ++h)
        require(std::any_of(chart.sweeps.begin(),chart.sweeps.end(),[&](Sweep s) {
            return s.hand == h && s.to != s.from;
        }),"both lasers move");
    bool rejected = false;
    try { parseChart("t=120\n--\n0000|00|--\n--\n","invalid",6); }
    catch (const std::runtime_error&) { rejected = true; }
    require(rejected,"song with no playable notes");
    Rotation neutral{0.6f,0,0,0.8f};
    require(std::abs(twist(neutral,neutral*roll(2),40,3)) < 0.001f,"dead zone");
    require(std::abs(twist(neutral,neutral*roll(-21.5f),40,3)+0.5f) < 0.001f,"local twist");
    require(twist(neutral,neutral*roll(60),40,3) == 1,"clamp");
    std::ifstream track("Elise.pcm",std::ios::binary);
    auto pcm = prepareTrack(std::string(std::istreambuf_iterator<char>(track),{}),chart.duration);
    practiceTests(chart,pcm);
    timingTests(chart,pcm);
    require(pcm.size() == SampleRate*51,"tail for timing offsets");
    require(std::all_of(pcm.begin(),pcm.end(),[](float sample) { return std::abs(sample) <= 1; }),"pcm range");
    require(*std::max_element(pcm.begin(),pcm.end()) > 0.4f,"audible samples");

    // Exercise the stereo callback's actual USC DSP chain without AAudio.
    std::vector<float> dry(24000);
    for (size_t i = 0; i < dry.size(); ++i) dry[i] = pcm[2*SampleRate + i/2];
    EffectRack baseline;
    auto reference = dry;
    baseline.process(reference.data(),12000);
    for (auto fx : {Effects{16,0,0}, Effects{0,5,0}, Effects{0,0,0.6f}})
    {
        EffectRack rack;
        rack.set(fx);
        auto wet = dry;
        rack.process(wet.data(),12000);
        require(wet != reference && std::all_of(wet.begin(),wet.end(),[](float s) {
            return std::isfinite(s) && std::abs(s) <= 1;
        }),"DSP changes stereo samples without clipping");
    }
    Input buttons;
    buttons.setHand(0,0,0,true,rest());
    buttons.setHand(1,0,0,true,rest());
    require(buttons.down == std::array<bool,6>{false,false,false,false,true,true},"X and A control FX");
    buttons.setHand(0,0,1,false,rest());
    buttons.setHand(1,0,1,false,rest());
    require(buttons.down == std::array<bool,6>{true,false,false,true,false,false},"outer grips");
    buttons.setHand(0,1,0,false,rest());
    buttons.setHand(1,1,0,false,rest());
    require(buttons.down == std::array<bool,6>{false,true,true,false,false,false},"inner triggers");
    Game game(chart);
    aim(game,1);
    require(game.tutorial,"point at tutorial");
    game.update(game.input,0);
    require(game.tutorial,"held trigger");
    step(game,0,true);
    aim(game,2);
    aim(game,2);
    aim(game,0);
    aim(game,1);
    aim(game,2);
    step(game,-1);
    Input manual = rest();
    manual.horizontal = 1;
    game.update(rest(),0);
    game.update(manual,0);
    require(game.settings.speed == 410 && game.ahead() < 1.65f,"speed setting");
    require(game.settings.range == 35 && game.settings.deadZone == 3 && game.settings.offsetMs == 10,"settings");
    aim(game,9);
    aim(game,0);
    require(game.page == Page::Ready,"ray song select");
    game.update({},0);
    Input missing;
    missing.down[Input::A] = true;
    game.update(missing,0);
    require(game.page == Page::Ready,"both hands required");
    Input sideways = rest();
    game.update(sideways,0);
    sideways.horizontal = -1;
    game.update(sideways,0);
    game.update(sideways,0);
    require(game.selected == Game::BackRow && game.noteSpeed() == 410 && game.settings.speed == 410,
            "left selects Back without editing speed");
    game.update(rest(),0);
    sideways.horizontal = 1;
    game.update(sideways,0);
    require(game.selected == Game::PlayRow,"right returns to Play");
    step(game);
    auto in = rest();
    in.down[0] = true;
    game.update(in,2.09f);
    require(game.score.good == 1,"good window");
    game.update(in,2.84f);
    require(game.score.miss == 1 && game.score.combo == 0,"miss breaks combo");
    Game reset(chart);
    reset.settings.mode=Mode::Wrist;
    step(reset);
    Input click = rest();
    click.center = true;
    click.grips[0] = roll(12);
    reset.update(click,0);
    require(reset.centered,"manual preview center");
    click.center = false;
    reset.update(click,0);
    step(reset);
    reset.update(click,0.1f);
    require(reset.page == Page::Playing && std::abs(reset.dial[0]) < 0.001f,"start preserves center");
    click.down[0] = true;
    reset.update(click,2.f);
    int before = reset.score.points;
    click.center = true;
    click.grips[0] = roll(-12);
    reset.update(click,2.02f);
    require(reset.centered && reset.dial[0] == 0 && reset.score.points == before &&
            before > 0 && reset.time == 2.02f && reset.page == Page::Playing,"mid-song reset");
    click.grips[0] = roll(-6);
    reset.update(click,2.04f);
    require(!reset.centered && reset.dial[0] > 0,"held click does not pin movement");
    reset.suspend();
    reset.update(rest(),0);
    click.horizontal = 1;
    reset.update(click,0);
    require(reset.centered && reset.page == Page::Paused && reset.settings.speed == 400,
            "click during pause does not change speed");
    // The stage stays fixed while the player leans forward and looks down.
    // Both dial rings must remain visible without moving the physical input.
    Game close(chart);
    close.settings.arcade=false;
    step(close);
    step(close);
    auto near = rest();
    Point head{0.2f,-0.14f,-0.41f};
    Rotation view{-0.28f,0,0,0.96f};
    near.hands = {head,head};
    close.update(near,0);
    Scene scene;
    scene.draw(close,head,view);
    for (int h = 0; h < 2; ++h)
    {
        bool visible = false;
        for (const auto& v : scene.vertices)
        {
            if (v.a != 190 || v.r != (h ? 255 : 84)) continue;
            auto p = v.position;
            require(std::abs(p.z-StrikeZ)<.001f && std::abs(p.x-(h ? .528f : -.528f))<.05f &&
                    std::abs(p.y-StrikeY)<.05f,"dial remains fixed beside the track");
            visible = true;
        }
        require(visible && close.input.hands[h].z == head.z,"near dial visible without changing input");
    }
    Game preview(chart);
    preview.settings.mode=Mode::Wrist;
    preview.settings.arcade = false;
    step(preview);
    preview.update(rest(),0);
    Input turn = rest();
    turn.grips[0] = roll(20);
    for (int i = 0; i < 10; ++i) preview.update(turn,0);
    require(preview.dial[0] > 0.6f && preview.dial[1] == 0,"independent absolute wrist");
    turn.center = true;
    preview.update(turn,0);
    require(preview.dial[0] == 0,"recenter");
    turn.center = false;
    turn.down[Input::X] = true;
    preview.update(turn,0);
    require(preview.settings.mode == Mode::Dial,"X cycles to dial");
    turn.down[Input::X] = false;
    for (int i = 0; i < 60; ++i)
    {
        turn.grips[0] = roll(20+i);
        preview.update(turn,0);
    }
    require(preview.movement[0] > 0 && std::abs(preview.dial[0])<1.f,"dial wraps beyond calibrated range");
    turn.down[Input::X] = true;
    preview.update(turn,0);
    require(preview.settings.mode == Mode::Arc,"X cycles to arc");
    step(preview);
    auto offPath = rest();
    offPath.hands[0].y -= 0.16f;
    for (int i = 0; i <= 19*72; ++i) preview.update(offPath,i/72.f);
    require(!preview.onPath[0] && preview.effects.laser == 0,"missed arc does not activate filter");
    Game cabinet(chart);
    startFull(cabinet,Mode::Arc);
    for (int i=0;i<=18*72;++i) cabinet.update(offPath,i/72.f);
    require(cabinet.onPath[0],"cabinet Arc ignores vertical hand displacement");
    Game assisted(chart);
    startFull(assisted,Mode::Point);
    auto offset=rest();
    offset.aim[0]={0.175f,StrikeY+.16f,StrikeZ};
    for (int i=0;i<=18*72;++i) assisted.update(offset,i/72.f);
    require(assisted.onPath[0],"default Point assist captures an imprecise aim");
    traceTests(chart);
    for (int hz : {72,90,120})
    {
        swipeTest(chart,hz,0,21.375f,1,true);
        swipeTest(chart,hz,1,25.375f,1,true);
        swipeTest(chart,hz,0,21.375f,-1,false);
        swipeTest(chart,hz,0,21.375f,0,false);
        swipeTest(chart,hz,0,18.625f,1,false);
        countInTests(chart,hz);
        perfectRun(chart,hz,Mode::Point);
        perfectRun(chart,hz);
        perfectRun(chart,hz,Mode::Arc);
        perfectRun(chart,hz,Mode::Dial);
        perfectRun(chart,hz,Mode::Knob);
    }
}
