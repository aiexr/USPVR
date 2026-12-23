#include "Audio.hpp"
#include "Renderer.hpp"
#include <android/asset_manager.h>
#include <android/log.h>
#include <android/input.h>
#include <android/keycodes.h>
#include <android_native_app_glue.h>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <memory>
#include <future>
#include <json.hpp>
#include <stdexcept>
#include <sstream>

namespace vr
{
#define LOG(...) __android_log_print(ANDROID_LOG_INFO, "USP-VR", __VA_ARGS__)

void check(XrResult result, const char* operation)
{
    if (XR_FAILED(result))
        throw std::runtime_error(std::string(operation) + " failed " + std::to_string(result));
}

static std::string loadAsset(AAssetManager* manager, const char* name)
{
    auto file = AAssetManager_open(manager,name, AASSET_MODE_BUFFER);
    if (!file) throw std::runtime_error(std::string("Missing asset ")+name);
    std::unique_ptr<AAsset,decltype(&AAsset_close)> asset(file,AAsset_close);
    auto bytes = static_cast<const char*>(AAsset_getBuffer(asset.get()));
    if (!bytes) throw std::runtime_error(std::string("Unreadable asset ")+name);
    return std::string(bytes,AAsset_getLength(asset.get()));
}

static XrPath path(XrInstance instance, const char* name)
{
    XrPath value;
    XR(xrStringToPath(instance,name,&value));
    return value;
}

// Optional optical input, adapted from WashingVR's Quest OpenXR backend.
struct HandTracking
{
    bool enabled = false, aim = false, source = false;
    XrHandTrackerEXT trackers[2]{};
    PFN_xrLocateHandJointsEXT locate{};
    PFN_xrDestroyHandTrackerEXT destroy{};

    void init(XrInstance instance, XrSystemId system, XrSession session)
    {
        if (!enabled) return;
        XrSystemHandTrackingPropertiesEXT support{XR_TYPE_SYSTEM_HAND_TRACKING_PROPERTIES_EXT};
        XrSystemProperties props{XR_TYPE_SYSTEM_PROPERTIES,&support};
        if (XR_FAILED(xrGetSystemProperties(instance,system,&props)) || !support.supportsHandTracking) return;
        PFN_xrCreateHandTrackerEXT create{};
        if (XR_FAILED(xrGetInstanceProcAddr(instance,"xrCreateHandTrackerEXT",reinterpret_cast<PFN_xrVoidFunction*>(&create))) ||
            XR_FAILED(xrGetInstanceProcAddr(instance,"xrLocateHandJointsEXT",reinterpret_cast<PFN_xrVoidFunction*>(&locate))) ||
            XR_FAILED(xrGetInstanceProcAddr(instance,"xrDestroyHandTrackerEXT",reinterpret_cast<PFN_xrVoidFunction*>(&destroy)))) return;
        // Never interpret joints synthesized from a controller as key presses.
        XrHandTrackingDataSourceEXT bare = XR_HAND_TRACKING_DATA_SOURCE_UNOBSTRUCTED_EXT;
        XrHandTrackingDataSourceInfoEXT filter{XR_TYPE_HAND_TRACKING_DATA_SOURCE_INFO_EXT,nullptr,1,&bare};
        for (int h=0; h<2; ++h)
        {
            XrHandTrackerCreateInfoEXT info{XR_TYPE_HAND_TRACKER_CREATE_INFO_EXT,source ? &filter : nullptr,
                h ? XR_HAND_RIGHT_EXT : XR_HAND_LEFT_EXT, XR_HAND_JOINT_SET_DEFAULT_EXT};
            const auto result = create(session,&info,&trackers[h]);
            if (XR_FAILED(result)) trackers[h] = XR_NULL_HANDLE;
            LOG("Hand tracker %d result %d, aim %d",h,int(result),aim);
        }
    }

    bool sample(int h, XrSpace local, XrTime time, const XrPosef& origin, const Game& game, Input& input)
    {
        if (!trackers[h]) return false;
        XrHandJointsLocateInfoEXT info{XR_TYPE_HAND_JOINTS_LOCATE_INFO_EXT,nullptr,local,time};
        XrHandJointLocationEXT joints[XR_HAND_JOINT_COUNT_EXT]{};
        XrHandTrackingAimStateFB ray{XR_TYPE_HAND_TRACKING_AIM_STATE_FB};
        XrHandJointLocationsEXT pose{XR_TYPE_HAND_JOINT_LOCATIONS_EXT,aim ? &ray : nullptr,
                                     XR_FALSE,XR_HAND_JOINT_COUNT_EXT,joints};
        if (XR_FAILED(locate(trackers[h],&info,&pose)) || !pose.isActive) return false;
        const auto inv = inverse(rotation(origin.orientation));
        auto stage = [&](XrVector3f p) { return rotate(inv,relative(p,origin.position)); };
        auto tracked = [&](int joint) { return (joints[joint].locationFlags & XR_SPACE_LOCATION_POSITION_TRACKED_BIT) != 0; };
        auto position = [&](int joint) -> std::optional<Point> {
            if (!(joints[joint].locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT)) return {};
            return stage(joints[joint].pose.position);
        };
        const auto palm = position(XR_HAND_JOINT_PALM_EXT);
        const auto& joint = joints[XR_HAND_JOINT_PALM_EXT];
        if (!palm || !tracked(XR_HAND_JOINT_PALM_EXT) || !(joint.locationFlags & XR_SPACE_LOCATION_ORIENTATION_VALID_BIT)) return false;
        input.optical[h] = input.positioned[h] = input.tracked[h] = true;
        input.hands[h] = *palm;
        input.grips[h] = inv * rotation(joint.pose.orientation);
        input.wrists[h] = position(XR_HAND_JOINT_WRIST_EXT);
        constexpr int tips[] = {XR_HAND_JOINT_THUMB_TIP_EXT,XR_HAND_JOINT_INDEX_TIP_EXT,
            XR_HAND_JOINT_MIDDLE_TIP_EXT,XR_HAND_JOINT_RING_TIP_EXT,XR_HAND_JOINT_LITTLE_TIP_EXT};
        for (size_t i=0; i<input.fingers[h].size(); ++i)
        {
            auto& finger = input.fingers[h][i];
            finger.tip = position(tips[i]);
            // Some runtimes infer the pad beyond the tracked distal bone.
            // Accept that short extension only while the end joint is tracked.
            finger.inferred = !tracked(tips[i]) && !tracked(tips[i]-1);
            // OpenXR orders each chain from the wrist towards its tip.
            finger.distal = position(tips[i]-1);
            finger.bend = position(tips[i]-2);
            finger.base = position(tips[i]-3);
        }
        // Project the system pointer separately so wrist roll still drives Dial.
        const bool valid = ray.status & XR_HAND_TRACKING_AIM_VALID_BIT_FB;
        const auto wrist = input.grips[h];
        if (valid) input.grips[h] = inv * rotation(ray.aimPose.orientation);
        input.setAim(h,valid ? stage(ray.aimPose.position) : *palm,game.menuLayout(),
                     game.page == Page::Playing ? game.settings.monitorZ() : StrikeZ);
        input.grips[h] = wrist;
        if (game.page != Page::Playing && !(ray.status & XR_HAND_TRACKING_AIM_SYSTEM_GESTURE_BIT_FB))
        {
            const auto& thumb = input.fingers[h][0].tip;
            const auto& index = input.fingers[h][1].tip;
            bool pinch = valid && (ray.status & XR_HAND_TRACKING_AIM_INDEX_PINCHING_BIT_FB);
            if (!aim && thumb && index && tracked(tips[0]) && tracked(tips[1]))
                pinch = std::hypot(thumb->x-index->x,thumb->y-index->y,thumb->z-index->z) < .025f;
            if (h) input.down[Input::RightTrigger] = pinch;
            else input.back |= pinch;
        }
        return true;
    }
};

struct Controls
{
    HandTracking optical;
    XrActionSet set{};
    XrAction trigger[2]{}, grip[2]{}, face[2]{}, posture[2]{}, aim[2]{}, center{}, click[2]{}, stick{}, rightStick{}, horizontal{}, back{}, menu{}, haptic[2]{};
    XrSpace hands[2]{}, pointer[2]{};
    XrResult lastHapticResult[2]{};

    void vibrate(XrSession session, int hand, float amplitude)
    {
        XrHapticActionInfo action{XR_TYPE_HAPTIC_ACTION_INFO,nullptr,haptic[hand]};
        // Shorter clicks keep typing distinct from note and laser feedback.
        const XrDuration duration = amplitude < 0.2f ? 12000000 : 22000000;
        XrHapticVibration vibration{XR_TYPE_HAPTIC_VIBRATION,nullptr,duration,XR_FREQUENCY_UNSPECIFIED,amplitude};
        const auto result = xrApplyHapticFeedback(session,&action,reinterpret_cast<const XrHapticBaseHeader*>(&vibration));
        if (result != lastHapticResult[hand])
        {
            LOG("OpenXR %s haptics result %d",hand ? "right" : "left",int(result));
            lastHapticResult[hand] = result;
        }
    }

    void init(XrInstance instance, XrSession session)
    {
        XrActionSetCreateInfo info{XR_TYPE_ACTION_SET_CREATE_INFO};
        std::snprintf(info.actionSetName,sizeof(info.actionSetName),"rhythm");
        std::snprintf(info.localizedActionSetName,sizeof(info.localizedActionSetName),"Rhythm");
        XR(xrCreateActionSet(instance,&info,&set));
        std::vector<XrActionSuggestedBinding> bindings;
        auto bind = [&](int hand, const char* name, const char* component, XrActionType type)
        {
            XrActionCreateInfo create{XR_TYPE_ACTION_CREATE_INFO};
            create.actionType = type;
            std::snprintf(create.actionName,sizeof(create.actionName),"%s_%s",hand ? "right" : "left",name);
            std::snprintf(create.localizedActionName,sizeof(create.localizedActionName),"%s %s",hand ? "Right" : "Left",name);
            XrAction action;
            XR(xrCreateAction(set,&create,&action));
            std::string binding = hand ? "/user/hand/right/" : "/user/hand/left/";
            binding += type == XR_ACTION_TYPE_VIBRATION_OUTPUT ? "output/" : "input/";
            binding += component;
            bindings.push_back({action,path(instance,binding.c_str())});
            return action;
        };
        for (int h = 0; h < 2; ++h)
        {
            trigger[h] = bind(h,"trigger","trigger/value",XR_ACTION_TYPE_FLOAT_INPUT);
            grip[h] = bind(h,"grip","squeeze/value",XR_ACTION_TYPE_FLOAT_INPUT);
            click[h] = bind(h,"recenter","thumbstick/click",XR_ACTION_TYPE_BOOLEAN_INPUT);
            face[h] = bind(h,"button",h ? "a/click" : "x/click",XR_ACTION_TYPE_BOOLEAN_INPUT);
            haptic[h] = bind(h,"pulse","haptic",XR_ACTION_TYPE_VIBRATION_OUTPUT);
            aim[h] = bind(h,"point","aim/pose",XR_ACTION_TYPE_POSE_INPUT);
            posture[h] = bind(h,"pose","grip/pose",XR_ACTION_TYPE_POSE_INPUT);
        }
        center = bind(0,"center","y/click",XR_ACTION_TYPE_BOOLEAN_INPUT);
        menu = bind(0,"pause","menu/click",XR_ACTION_TYPE_BOOLEAN_INPUT);
        back = bind(1,"back","b/click",XR_ACTION_TYPE_BOOLEAN_INPUT);
        horizontal = bind(0,"adjust","thumbstick/x",XR_ACTION_TYPE_FLOAT_INPUT);
        rightStick = bind(1,"scroll","thumbstick/y",XR_ACTION_TYPE_FLOAT_INPUT);
        stick = bind(0,"scroll","thumbstick/y",XR_ACTION_TYPE_FLOAT_INPUT);
        XrInteractionProfileSuggestedBinding suggested{XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING};
        suggested.interactionProfile = path(instance,"/interaction_profiles/oculus/touch_controller");
        suggested.countSuggestedBindings = bindings.size();
        suggested.suggestedBindings = bindings.data();
        XR(xrSuggestInteractionProfileBindings(instance,&suggested));
        XrSessionActionSetsAttachInfo attach{XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO};
        attach.countActionSets = 1;
        attach.actionSets = &set;
        XR(xrAttachSessionActionSets(session,&attach));
        auto space = [&](XrAction action, XrSpace& result)
        {
            XrActionSpaceCreateInfo create{XR_TYPE_ACTION_SPACE_CREATE_INFO};
            create.action = action;
            create.poseInActionSpace = Identity;
            XR(xrCreateActionSpace(session,&create,&result));
        };
        space(posture[0],hands[0]);
        space(posture[1],hands[1]);
        for (int h = 0; h < 2; ++h) space(aim[h],pointer[h]);
    }

    Input sample(XrSession session, XrSpace local, XrTime time, const XrPosef& origin, const Game& game)
    {
        XrActiveActionSet active{set,XR_NULL_PATH};
        XrActionsSyncInfo sync{XR_TYPE_ACTIONS_SYNC_INFO};
        sync.countActiveActionSets = 1;
        sync.activeActionSets = &active;
        XR(xrSyncActions(session,&sync));
        auto analog = [&](XrAction action)
        {
            XrActionStateGetInfo get{XR_TYPE_ACTION_STATE_GET_INFO,nullptr,action};
            XrActionStateFloat state{XR_TYPE_ACTION_STATE_FLOAT};
            XR(xrGetActionStateFloat(session,&get,&state));
            return state.isActive ? state.currentState : 0.f;
        };
        auto button = [&](XrAction action)
        {
            XrActionStateGetInfo get{XR_TYPE_ACTION_STATE_GET_INFO,nullptr,action};
            XrActionStateBoolean state{XR_TYPE_ACTION_STATE_BOOLEAN};
            XR(xrGetActionStateBoolean(session,&get,&state));
            return state.isActive && state.currentState;
        };
        Input input;
        input.back = game.page!=Page::Playing && button(back);
        input.menu = button(menu);
        if (button(click[0])) input.center |= Input::LeftStick;
        if (button(click[1])) input.center |= Input::RightStick;
        if (button(center)) input.center |= Input::Y;
        input.scroll = analog(stick);
        input.rightScroll = analog(rightStick);
        input.horizontal = analog(horizontal);
        for (int h = 0; h < 2; ++h)
        {
            auto inv = inverse(rotation(origin.orientation));
            XrSpaceLocation gripPose{XR_TYPE_SPACE_LOCATION}, ray{XR_TYPE_SPACE_LOCATION};
            XR(xrLocateSpace(hands[h],local,time,&gripPose));
            XR(xrLocateSpace(pointer[h],local,time,&ray));
            // OpenXR can keep reporting valid, inferred poses after tracking stops.
            constexpr auto position = XR_SPACE_LOCATION_POSITION_VALID_BIT | XR_SPACE_LOCATION_POSITION_TRACKED_BIT;
            constexpr auto orientation = XR_SPACE_LOCATION_ORIENTATION_VALID_BIT | XR_SPACE_LOCATION_ORIENTATION_TRACKED_BIT;
            input.positioned[h] = (gripPose.locationFlags & position) == position;
            if (!input.positioned[h] && (game.settings.arcade || game.page == Page::Home) &&
                optical.sample(h,local,time,origin,game,input)) continue;
            input.setHand(h,analog(trigger[h]),analog(grip[h]),button(face[h]),game.input);
            if (input.positioned[h]) input.hands[h] = rotate(inv,relative(gripPose.pose.position,origin.position));
            // The aim axis follows the forearm more closely than the grip axis.
            input.tracked[h] = (ray.locationFlags & orientation) == orientation;
            if (!input.tracked[h]) continue;
            input.grips[h] = inv * rotation(ray.pose.orientation);
            if ((ray.locationFlags & position) == position)
                input.setAim(h,rotate(inv,relative(ray.pose.position,origin.position)),game.menuLayout(),
                             game.page == Page::Playing && game.settings.arcade ? game.settings.monitorZ() : StrikeZ);
        }
        return input;
    }
};

class App
{
    XrInstance instance{};
    XrSession session{};
    XrTime lastFrame = 0;
    XrSpace local{};
    XrPosef origin = Identity;
    XrSessionState state = XR_SESSION_STATE_UNKNOWN;
    bool running = false, anchored = false, exit = false;
    Controls controls;
    std::unique_ptr<Renderer> renderer;
    Game game;
    Audio audio;
    std::string config;

    JNIEnv* env;
    ANativeActivity* activity;
    jmethodID request, poll, pollRadar, pollJacket, pollPreview, storePad, loadPad;
    std::string lastSettings,lastPad;
    std::string jacketId,previewId,activeLoad;
    bool previewPending=false,cancelledLoad=false;
    float dwell=0,warmIn=0,saveLibraryIn=0;
    std::chrono::steady_clock::time_point loadStart;
    std::future<SkillRadar> analyzing;
    std::string radarId;
    using Loaded = std::pair<Chart,std::vector<float>>;
    std::future<Loaded> loading;
    struct SongReply {
        std::string error,loaded,cache,pcm;
        std::vector<SongInfo> songs;
        int skipped=0;
    };
    std::future<SongReply> response;

    static SongReply parseReply(std::string bytes)
    {
        const auto json=nlohmann::json::parse(bytes);
        SongReply result;
        if (json.count("error")) result.error=json.at("error").get<std::string>();
        else if (json.count("loaded"))
        {
            result.loaded=json.at("loaded").get<std::string>();
            result.cache=json.at("cache").get<std::string>();
            result.pcm=json.at("pcm").get<std::string>();
        }
        else
        {
            result.skipped=json.value("skipped",0);
            const auto& items=json.at("local");
            result.songs.reserve(items.size());
            for (const auto& item:items)
            {
                SongInfo song;
                song.id=item.at("id").get<std::string>();
                song.title=item.at("title").get<std::string>();
                song.artist=item.at("artist").get<std::string>();
                song.level=item.value("level",0);
                song.bpm=item.value("bpm",0);
                song.levels=item.value("levels",std::string{});
                song.difficulty=item.value("difficulty",std::string{});
                song.folder=item.value("folder",std::string("Imports"));
                song.aliases=item.value("aliases",std::string{});
                song.favoriteId=item.value("favoriteId",std::string{});
                result.songs.push_back(std::move(song));
            }
        }
        return result;
    }

    static Loaded prepareSong(std::string id,std::string ksh,std::string pcm)
    {
        float duration=CountInDuration+pcm.size()/(2.f*SampleRate);
        auto song=parseChart(ksh,id,duration);
        return {std::move(song),prepareTrack(pcm,duration)};
    }

    void sendSongRequest(const std::string& op,const std::string& arg)
    {
        auto command=env->NewStringUTF(op.c_str());
        auto argument=env->NewStringUTF(arg.c_str());
        env->CallVoidMethod(activity->clazz,request,command,argument);
        env->DeleteLocalRef(command);
        env->DeleteLocalRef(argument);
        if (env->ExceptionCheck()) throw std::runtime_error("Song request failed");
    }

    std::optional<std::string> pollBytes(jmethodID method)
    {
        auto data=static_cast<jbyteArray>(env->CallObjectMethod(activity->clazz,method));
        if (env->ExceptionCheck()) throw std::runtime_error("Song response failed");
        if (!data) return std::nullopt;
        std::string bytes(env->GetArrayLength(data),'\0');
        env->GetByteArrayRegion(data,0,bytes.size(),reinterpret_cast<jbyte*>(bytes.data()));
        env->DeleteLocalRef(data);
        if (env->ExceptionCheck()) throw std::runtime_error("Song data failed");
        return bytes;
    }

    // At most one preview is in flight. Skip intermediate rows on a fast
    // scroll and associate the reply with the original chart, never the row.
    void updateRadar()
    {
        try
        {
            if (analyzing.valid())
            {
                if (analyzing.wait_for(std::chrono::seconds(0))!=std::future_status::ready) return;
                game.cacheRadar(radarId,analyzing.get());
                radarId.clear();
            }
            if (radarId.empty())
            {
                radarId=game.pendingRadar();
                if (!radarId.empty()) sendSongRequest("radar",radarId);
                return;
            }
            auto bytes=pollBytes(pollRadar);
            if (!bytes) return;
            if (bytes->empty()) throw std::runtime_error("Chart unavailable");
            analyzing=std::async(std::launch::async,previewRadar,std::move(*bytes));
        }
        catch (const std::exception&)
        {
            if (env->ExceptionCheck()) env->ExceptionClear();
            game.cacheRadar(radarId,std::nullopt);
            radarId.clear();
        }
    }

    void updateMedia(float dt)
    {
        const auto& b=game.browser;
        const bool browsing=game.page==Page::Browser && !b.choosingFolder && !b.matches.empty();
        const std::string id=browsing ? b.matches[b.index].id : game.page==Page::Ready ? game.chart.id : "";
        if (previewId!=id)
        {
            audio.stopPreview();
            sendSongRequest("focus",id);
            previewId=id;
            previewPending=false;
            dwell=0;
            warmIn=.65f;
        }
        if (!id.empty() && dwell>=0)
        {
            dwell+=dt;
            if (dwell>=.15f || !game.loadingId.empty() || b.pinned || game.page==Page::Ready)
            {
                sendSongRequest("preview",id);
                previewPending=true;
                dwell=-1;
            }
        }
        // Give a settled selection a head start. Never queue whole songs
        // during a quick scroll, or decode the current playable chart again.
        if (browsing && id.size()==64 && id!=game.chart.id && game.loadingId.empty() &&
            warmIn>0 && (warmIn-=dt)<=0) sendSongRequest("warm",id);
        if (previewPending)
            if (auto bytes=pollBytes(pollPreview))
            {
                previewPending=false;
                audio.preview(*bytes);
            }

        // One tile in flight. Always prioritize the current selection over
        // neighboring rows, and attach late results to their original ID.
        if (!jacketId.empty())
        {
            auto bytes=pollBytes(pollJacket);
            if (!bytes) return;
            renderer->putJacket(jacketId,*bytes);
            jacketId.clear();
        }
        auto need=[&](const std::string& key) {
            if (key.size()==64 && !renderer->knownJacket(key)) jacketId=key;
        };
        need(id);
        if (browsing)
            for (int row=b.top;jacketId.empty() && row<b.top+SongBrowser::Rows && row<int(b.matches.size());++row)
                need(b.matches[row].id);
        if (!jacketId.empty()) sendSongRequest("jacket",jacketId);
    }

    void updateSongs()
    {
        if (!game.waiting && game.loadingId.empty() && activeLoad.empty()) return;
        try
        {
            // Drain the previous request before reusing selected.ksh. A new
            // choice can replace the queued request at any point meanwhile.
            if (!activeLoad.empty() && activeLoad!=game.loadingId && !cancelledLoad)
            {
                cancelledLoad=true;
                sendSongRequest("cancelLoad","");
            }
            if (loading.valid())
            {
                if (loading.wait_for(std::chrono::seconds(0))!=std::future_status::ready) return;
                auto result=loading.get();
                activeLoad.clear();
                if (cancelledLoad) return;
                audio.replaceTrack(std::move(result.second));
                game.chooseChart(std::move(result.first));
                LOG("Chart ready in %lld ms",static_cast<long long>(std::chrono::duration_cast<std::chrono::milliseconds>(
                    std::chrono::steady_clock::now()-loadStart).count()));
                return;
            }
            if (activeLoad.empty() && !game.songRequest.empty())
            {
                auto op=std::exchange(game.songRequest,{});
                const auto& arg=game.songArgument;
                cancelledLoad=false;
                if (op=="load")
                {
                    activeLoad=arg;
                    loadStart=std::chrono::steady_clock::now();
                }
                if (op=="load" && (arg=="Switchyard" || arg=="Undertow"))
                {
                    loading=std::async(std::launch::async,[assets=activity->assetManager,id=arg]{
                        return prepareSong(id,loadAsset(assets,(id+".ksh").c_str()),loadAsset(assets,(id+".pcm").c_str()));
                    });
                    return;
                }
                sendSongRequest(op,arg);
                return;
            }
            if (!response.valid())
            {
                auto bytes=pollBytes(poll);
                if (!bytes) return;
                // Decoding thousands of chart headers can block several XR frames.
                response=std::async(std::launch::async,parseReply,std::move(*bytes));
                return;
            }
            if (response.wait_for(std::chrono::seconds(0))!=std::future_status::ready) return;
            auto reply=response.get();
            if (cancelledLoad) { activeLoad.clear(); return; }
            if (!reply.error.empty()) { activeLoad.clear(); game.songError(reply.error); }
            else if (!reply.loaded.empty())
            {
                if (reply.loaded!=activeLoad) throw std::runtime_error("Unexpected chart");
                const auto path=reply.cache+"/selected.ksh";
                const auto& id=reply.loaded;
                loading=std::async(std::launch::async,[id,path,pcm=reply.pcm] {
                    auto read=[](const std::string& file) {
                        std::ifstream input(file,std::ios::binary|std::ios::ate);
                        const auto size=input.tellg();
                        if (size<=0 || size>600*SampleRate*2) throw std::runtime_error("Invalid cache size");
                        std::string data(size_t(size),'\0');
                        input.seekg(0);
                        if (!input.read(data.data(),data.size())) throw std::runtime_error("Incomplete audio cache");
                        return data;
                    };
                    return prepareSong(id,read(path),read(pcm));
                });
            }
            else { renderer->clearJackets(); game.scanComplete(std::move(reply.songs),reply.skipped); }
        }
        catch (const std::exception&)
        {
            if (env->ExceptionCheck()) env->ExceptionClear();
            activeLoad.clear();
            if (!cancelledLoad) game.songError("Could not load song. Check chart and audio.");
        }
    }

    void pause()
    {
        audio.stopPreview();
        previewPending=false;
        previewId.clear();
        audio.pause();
        game.suspend();
    }

    void save()
    {
        std::ostringstream data;
        game.saveSettings(data);
        const auto bytes=data.str();
        if (bytes!=lastSettings)
        {
            // A package replacement can stop the process during a write.
            const auto temp=config+".tmp";
            std::ofstream stored(temp);
            stored<<bytes;
            stored.close();
            if (stored && std::rename(temp.c_str(),config.c_str())==0) lastSettings=bytes;
            else LOG("Could not save settings");
        }
        const auto profile=game.controllerProfile();
        if (!profile.empty() && profile!=lastPad)
        {
            auto value=env->NewStringUTF(profile.c_str());
            env->CallVoidMethod(activity->clazz,storePad,game.gamepad.buttonId(),game.gamepad.knobId(),value);
            env->DeleteLocalRef(value);
            lastPad=profile;
        }
    }

    void restorePad()
    {
        if (game.gamepad.learning()) return;
        auto data=static_cast<jstring>(env->CallObjectMethod(activity->clazz,loadPad));
        if (!data)
        {
            // A USB controller may have been unplugged while suspended.
            // Never leave its old device number bound to a different device.
            game.gamepad = {};
            lastPad.clear();
            return;
        }
        const char* bytes=env->GetStringUTFChars(data,nullptr);
        std::istringstream row(bytes);
        if (game.restoreController(row)) lastPad=game.controllerProfile();
        env->ReleaseStringUTFChars(data,bytes);
        env->DeleteLocalRef(data);
    }

    PFN_xrGetDisplayRefreshRateFB getRate{};
    PFN_xrRequestDisplayRefreshRateFB requestRate{};

    void initRefreshRates()
    {
        PFN_xrEnumerateDisplayRefreshRatesFB enumerate{};
        if (XR_FAILED(xrGetInstanceProcAddr(instance,"xrEnumerateDisplayRefreshRatesFB",reinterpret_cast<PFN_xrVoidFunction*>(&enumerate))) ||
            XR_FAILED(xrGetInstanceProcAddr(instance,"xrGetDisplayRefreshRateFB",reinterpret_cast<PFN_xrVoidFunction*>(&getRate))) ||
            XR_FAILED(xrGetInstanceProcAddr(instance,"xrRequestDisplayRefreshRateFB",reinterpret_cast<PFN_xrVoidFunction*>(&requestRate)))) return;
        uint32_t count = 0;
        if (XR_FAILED(enumerate(session,0,&count,nullptr)) || !count) return;
        std::vector<float> rates(count);
        if (XR_FAILED(enumerate(session,count,&count,rates.data()))) return;
        rates.resize(count);
        game.setRefreshRates(rates);
        for (float hz : rates) LOG("Supported refresh rate %.2f Hz",hz);
    }

    void readRefreshRate()
    {
        float hz = 0;
        if (getRate && XR_SUCCEEDED(getRate(session,&hz))) game.activeHz = std::lround(hz);
    }

    void applyRefreshRate(int previous)
    {
        // A successful request is asynchronous. Only the runtime's reported
        // rate belongs in the active display readout.
        const auto result = requestRate(session,float(game.settings.refreshHz));
        LOG("Requested %d Hz (0 = auto), result %d",game.settings.refreshHz,int(result));
        game.refreshRejected = XR_FAILED(result);
        if (game.refreshRejected) game.settings.refreshHz = previous;
    }

    void events()
    {
        for (;;)
        {
            XrEventDataBuffer event{XR_TYPE_EVENT_DATA_BUFFER};
            auto result = xrPollEvent(instance,&event);
            if (result == XR_EVENT_UNAVAILABLE) return;
            XR(result);
            if (event.type == XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING) { exit = true; return; }
            if (event.type == XR_TYPE_EVENT_DATA_REFERENCE_SPACE_CHANGE_PENDING)
            {
                pause();
                anchored = false;
            }
            if (event.type == XR_TYPE_EVENT_DATA_DISPLAY_REFRESH_RATE_CHANGED_FB)
            {
                const auto* change = reinterpret_cast<const XrEventDataDisplayRefreshRateChangedFB*>(&event);
                game.activeHz = std::lround(change->toDisplayRefreshRate);
                LOG("Active refresh rate %d Hz",game.activeHz);
                continue;
            }
            if (event.type != XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED) continue;
            state = reinterpret_cast<XrEventDataSessionStateChanged*>(&event)->state;
            LOG("OpenXR state %d",state);
            if (state != XR_SESSION_STATE_FOCUSED) { pause(); audio.close(); }
            if (state == XR_SESSION_STATE_FOCUSED)
            {
                readRefreshRate();
                if (game.settings.refreshHz && game.refreshRates.size()>1) applyRefreshRate(0);
            }
            if (state == XR_SESSION_STATE_READY)
            {
                XrSessionBeginInfo begin{XR_TYPE_SESSION_BEGIN_INFO};
                begin.primaryViewConfigurationType = Stereo;
                XR(xrBeginSession(session,&begin));
                running = true;
                anchored = false;
            }
            if (state == XR_SESSION_STATE_STOPPING)
            {
                XR(xrEndSession(session));
                running = false;
            }
            if (state == XR_SESSION_STATE_EXITING || state == XR_SESSION_STATE_LOSS_PENDING) exit = true;
        }
    }

    void update(XrTime time)
    {
        auto next = controls.sample(session,local,time,origin,game);
        if (lastFrame && time > lastFrame) next.frameSeconds = float(time - lastFrame) * 1.e-9f;
        lastFrame = time;
        auto page = game.page;
        const auto favoriteCount = game.favorites.size();
        const auto speedFeedback=game.speedFeedback;
        const auto mode = game.settings.mode;
        const bool arcade = game.settings.arcade;
        const int refreshHz = game.settings.refreshHz;
        const auto run = game.runId;
        const bool dragging = game.scrubbing;
        const int seek = game.practiceStart, rate = game.practiceRate;
        const bool playing = game.usesAudio() || page == Page::Practice;
        const auto seconds = !audio.ensureOutput() ? std::nullopt : playing ? audio.seconds() : std::optional<float>{0.f};
        if (game.gamepad.learning()) lastPad.clear();
        if (seconds) game.update(next,*seconds);
        else game.suspend();
        if (page != Page::Cabinet && game.page == Page::Cabinet) readRefreshRate();
        if (requestRate && refreshHz != game.settings.refreshHz)
        {
            applyRefreshRate(refreshHz);
            if (!game.refreshRejected) save();
        }
        updateSongs();
        updateRadar();
        updateMedia(next.frameSeconds);
        if (game.page == Page::Practice)
        {
            if (page != game.page || seek != game.practiceStart || rate != game.practiceRate ||
                (!dragging && game.scrubbing))
                audio.play(game,true);
        }
        else if (playing && !game.usesAudio()) audio.pause();
        if (seconds && game.cue != MenuCue::None) audio.cue(game.cue);
        if (game.centered) LOG("Hands centered, mode %s at %.3f",game.settings.modeName(),game.time);
        audio.effects.set(game.effects);
        for (int h=0; h<2; ++h)
            if (game.pulse[h] > 0 && next.tracked[h] && !next.optical[h]) controls.vibrate(session,h,game.pulse[h]);
        if (page == game.page)
        {
            // Android can kill the process without pausing. Checkpoint once
            // scrolling settles rather than writing on every pointer move.
            if (page==Page::Browser && !game.waiting)
            {
                if (game.cue!=MenuCue::None) saveLibraryIn=.6f;
                else if (saveLibraryIn>0 && (saveLibraryIn-=next.frameSeconds)<=0) save();
            }
            // Persist edits without requiring Back. Coalesce live knob turns.
            if (mode!=game.settings.mode || arcade!=game.settings.arcade || favoriteCount!=game.favorites.size() ||
                (speedFeedback>.75f && game.speedFeedback<=.75f) ||
                (game.cue==MenuCue::Change && (page==Page::Cabinet || page==Page::Settings || page==Page::Controller)) ||
                (page==Page::Controller && game.gamepad.active() && lastPad.empty())) save();
            return;
        }
        saveLibraryIn=0;
        if (game.page == Page::Playing)
            LOG("USC %d judgments, speed %d, mode %s",game.score.total,game.noteSpeed(),game.trackingSettings().modeName());
        if (game.page == Page::Results)
        {
            std::ofstream log(config+".scores",std::ios::app);
            game.scores.back().write(log);
            log.close();
            game.saveFailed = !log;
            LOG("USC score %d, super %d crit %d near %d error %d",game.score.points,game.score.super,
                game.score.critical(),game.score.good,game.score.miss);
        }
        LOG("Page %d -> %d, song %.3f, combo %d",int(page),int(game.page),game.time,game.score.combo);
        if (game.usesAudio()) audio.play(game,game.page == Page::Metronome || run != game.runId);
        if (game.page == Page::Results || page == Page::Playing || page == Page::Controller || page == Page::Cabinet ||
            page == Page::Settings || page == Page::Browser || page == Page::Ready || page == Page::Paused || page == Page::Speed ||
            page == Page::Timing || page == Page::Comfort) save();
        if (game.page == Page::Quit) exit = true;
    }

    void frame()
    {
        XrFrameState frame{XR_TYPE_FRAME_STATE};
        XR(xrWaitFrame(session,nullptr,&frame));
        XR(xrBeginFrame(session,nullptr));
        XrFrameEndInfo end{XR_TYPE_FRAME_END_INFO};
        end.displayTime = frame.predictedDisplayTime;
        end.environmentBlendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
        XrCompositionLayerProjection layer{XR_TYPE_COMPOSITION_LAYER_PROJECTION};
        XrCompositionLayerProjectionView eyes[2];
        auto header = reinterpret_cast<const XrCompositionLayerBaseHeader*>(&layer);
        XrView views[2] = {{XR_TYPE_VIEW},{XR_TYPE_VIEW}};
        XrViewState pose{XR_TYPE_VIEW_STATE};
        XrViewLocateInfo locate{XR_TYPE_VIEW_LOCATE_INFO,nullptr,Stereo,end.displayTime,local};
        uint32_t count = 0;
        if (frame.shouldRender) XR(xrLocateViews(session,&locate,&pose,2,&count,views));
        constexpr auto valid = XR_VIEW_STATE_ORIENTATION_VALID_BIT | XR_VIEW_STATE_POSITION_VALID_BIT;
        if (count == 2 && (pose.viewStateFlags & valid) == valid)
        {
            if (!anchored)
            {
                auto a = views[0].pose.position, b = views[1].pose.position;
                origin.position = {(a.x+b.x)/2,(a.y+b.y)/2,(a.z+b.z)/2};
                auto forward = rotate(rotation(views[0].pose.orientation),{0,0,-1});
                float angle = std::atan2(-forward.x,-forward.z) / 2;
                origin.orientation = {0,std::sin(angle),0,std::cos(angle)};
                anchored = true;
                LOG("Stereo origin set");
            }
            if (state == XR_SESSION_STATE_FOCUSED) update(end.displayTime);
            renderer->render(game,origin,views,eyes);
            layer.space = local;
            layer.viewCount = 2;
            layer.views = eyes;
            end.layerCount = 1;
            end.layers = &header;
        }
        else if (game.usesAudio() || game.page == Page::Practice) pause();
        XR(xrEndFrame(session,&end));
    }

public:
    App(ANativeActivity* activity,JNIEnv* env) :
        game(parseChart(loadAsset(activity->assetManager,"Elise.ksh"),bundledChartId)),
        audio(prepareTrack(loadAsset(activity->assetManager,"Elise.pcm"),game.chart.duration)),
        config(std::string(activity->internalDataPath) + "/settings-elise"),env(env),activity(activity)
    {
        auto cls=env->GetObjectClass(activity->clazz);
        request=env->GetMethodID(cls,"requestSongs","(Ljava/lang/String;Ljava/lang/String;)V");
        poll=env->GetMethodID(cls,"pollSongs","()[B");
        pollJacket=env->GetMethodID(cls,"pollJacket","()[B");
        pollPreview=env->GetMethodID(cls,"pollPreview","()[B");
        storePad=env->GetMethodID(cls,"saveController","(IILjava/lang/String;)V");
        loadPad=env->GetMethodID(cls,"restoreController","()Ljava/lang/String;");
        pollRadar=env->GetMethodID(cls,"pollRadar","()[B");
        env->DeleteLocalRef(cls);
        if (!storePad || !loadPad || !request || !poll || !pollRadar || !pollJacket || !pollPreview) throw std::runtime_error("Missing song service");
        game.included={{"Switchyard","USP VR",10,174,0,0,0,"Switchyard",{}},
                       {"Undertow","USP VR",7,96,0,0,0,"Undertow",{}}};
        for (const auto& song:game.included)
            game.cacheRadar(song.id,previewRadar(loadAsset(activity->assetManager,(song.id+".ksh").c_str())));
        game.songRequest="scan";
        game.songArgument="startup";
        game.songStatus="Scanning songs...";
        game.waiting=true;
        std::ifstream stored(config);
        // Migrate calibration without overwriting the old song's local bests.
        if (!stored) stored.open(std::string(activity->internalDataPath)+"/settings");
        const bool existing=stored.is_open();
        game.loadSettings(stored);
        restorePad();
        std::ifstream scores(config+".scores");
        game.loadScores(scores);
        LOG("Settings %s, %zu favorites, %zu local scores",existing ? "found" : "new",game.favorites.size(),game.scores.size());
        LOG("Chart ready, %zu notes, %zu laser segments",game.chart.notes.size(),game.chart.sweeps.size());
    }

    void run(android_app* app)
    {
        auto activity = app->activity;
        PFN_xrInitializeLoaderKHR initialize = nullptr;
        XR(xrGetInstanceProcAddr(XR_NULL_HANDLE,"xrInitializeLoaderKHR",
                                 reinterpret_cast<PFN_xrVoidFunction*>(&initialize)));
        XrLoaderInitInfoAndroidKHR loader{XR_TYPE_LOADER_INIT_INFO_ANDROID_KHR,nullptr,activity->vm,activity->clazz};
        XR(initialize(reinterpret_cast<const XrLoaderInitInfoBaseHeaderKHR*>(&loader)));
        XrInstanceCreateInfoAndroidKHR android{XR_TYPE_INSTANCE_CREATE_INFO_ANDROID_KHR,nullptr,activity->vm,activity->clazz};
        std::vector<const char*> extensions{XR_KHR_ANDROID_CREATE_INSTANCE_EXTENSION_NAME,
                                            XR_KHR_OPENGL_ES_ENABLE_EXTENSION_NAME};
        uint32_t count = 0;
        XR(xrEnumerateInstanceExtensionProperties(nullptr,0,&count,nullptr));
        std::vector<XrExtensionProperties> available(count,{XR_TYPE_EXTENSION_PROPERTIES});
        XR(xrEnumerateInstanceExtensionProperties(nullptr,count,&count,available.data()));
        auto add = [&](const char* name) {
            for (const auto& item : available)
                if (std::string(item.extensionName) == name) { extensions.push_back(name); return true; }
            return false;
        };
        auto& optical = controls.optical;
        optical.enabled = add(XR_EXT_HAND_TRACKING_EXTENSION_NAME);
        if (optical.enabled)
        {
            optical.aim = add(XR_FB_HAND_TRACKING_AIM_EXTENSION_NAME);
            optical.source = add(XR_EXT_HAND_TRACKING_DATA_SOURCE_EXTENSION_NAME);
        }
        const bool refresh = add(XR_FB_DISPLAY_REFRESH_RATE_EXTENSION_NAME);
        XrInstanceCreateInfo info{XR_TYPE_INSTANCE_CREATE_INFO,&android};
        info.applicationInfo.apiVersion = XR_MAKE_VERSION(1,0,34);
        std::snprintf(info.applicationInfo.applicationName,sizeof(info.applicationInfo.applicationName),"USP VR");
        info.enabledExtensionCount = extensions.size();
        info.enabledExtensionNames = extensions.data();
        XR(xrCreateInstance(&info,&instance));
        XrSystemId system;
        XrSystemGetInfo get{XR_TYPE_SYSTEM_GET_INFO,nullptr,XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY};
        XR(xrGetSystem(instance,&get,&system));
        renderer = std::make_unique<Renderer>();
        renderer->init(instance,system,activity->assetManager);
        XrSessionCreateInfo create{XR_TYPE_SESSION_CREATE_INFO,&renderer->binding,0,system};
        XR(xrCreateSession(instance,&create,&session));
        XrReferenceSpaceCreateInfo space{XR_TYPE_REFERENCE_SPACE_CREATE_INFO,nullptr,XR_REFERENCE_SPACE_TYPE_LOCAL,Identity};
        XR(xrCreateReferenceSpace(session,&space,&local));
        controls.init(instance,session);
        controls.optical.init(instance,system,session);
        if (refresh) initRefreshRates();
        renderer->createEyes(instance,system,session);
        app->userData = this;
        app->onInputEvent = [](android_app* app, AInputEvent* event) -> int32_t {
            auto& pad = static_cast<App*>(app->userData)->game.gamepad;
            if (!pad.learning() && !pad.active()) return 0;
            const int source = AInputEvent_getSource(event);
            const bool controller = (source & AINPUT_SOURCE_GAMEPAD) == AINPUT_SOURCE_GAMEPAD ||
                                    (source & AINPUT_SOURCE_JOYSTICK) == AINPUT_SOURCE_JOYSTICK;
            const int id = AInputEvent_getDeviceId(event);
            if (AInputEvent_getType(event) == AINPUT_EVENT_TYPE_KEY)
            {
                const int action = AKeyEvent_getAction(event);
                if (action != AKEY_EVENT_ACTION_DOWN && action != AKEY_EVENT_ACTION_UP) return 0;
                const int code = AKeyEvent_getKeyCode(event);
                if (!controller)
                {
                    // A composite HID can label its buttons as a keyboard.
                    // Accept only physical controller keys while binding or bound.
                    if (id <= 0 || (source & AINPUT_SOURCE_KEYBOARD) != AINPUT_SOURCE_KEYBOARD) return 0;
                    const bool button = (code >= AKEYCODE_BUTTON_A && code <= AKEYCODE_BUTTON_MODE) ||
                                        (code >= AKEYCODE_BUTTON_1 && code <= AKEYCODE_BUTTON_16);
                    if (!button && code != AKEYCODE_D && code != AKEYCODE_F && code != AKEYCODE_J &&
                        code != AKEYCODE_K && code != AKEYCODE_C && code != AKEYCODE_M && code != AKEYCODE_ENTER) return 0;
                }
                if (code == AKEYCODE_UNKNOWN || AKeyEvent_getRepeatCount(event)>0) return 0;
                return pad.key(id,code,action == AKEY_EVENT_ACTION_DOWN,!controller);
            }
            if (!controller || AInputEvent_getType(event) != AINPUT_EVENT_TYPE_MOTION ||
                AMotionEvent_getAction(event) != AMOTION_EVENT_ACTION_MOVE) return 0;
            Gamepad::Axes axes{};
            const auto history = AMotionEvent_getHistorySize(event);
            for (size_t sample = 0; sample <= history; ++sample)
            {
                for (int i=0;i<int(axes.size());++i)
                    axes[i] = sample == history ? AMotionEvent_getAxisValue(event,i,0) :
                              AMotionEvent_getHistoricalAxisValue(event,i,0,sample);
                if (!pad.motion(id,axes)) return 0;
            }
            return 1;
        };
        app->onAppCmd = [](android_app* app, int32_t cmd)
        {
            auto& self = *static_cast<App*>(app->userData);
            if (cmd == APP_CMD_PAUSE || cmd == APP_CMD_INPUT_CHANGED) self.game.gamepad.release();
            if (cmd == APP_CMD_PAUSE) { self.pause(); self.save(); }
            if (cmd == APP_CMD_RESUME) self.restorePad();
        };
        while (!app->destroyRequested && !exit)
        {
            android_poll_source* source = nullptr;
            while (ALooper_pollOnce(running ? 0 : 25,nullptr,nullptr,reinterpret_cast<void**>(&source)) >= 0)
            {
                if (source) source->process(app,source);
                if (app->destroyRequested) return;
            }
            events();
            if (running && !exit) frame();
        }
    }

    ~App()
    {
        renderer.reset();
        for (auto tracker : controls.optical.trackers)
            if (tracker) controls.optical.destroy(tracker);
        if (session) xrDestroySession(session);
        if (controls.set) xrDestroyActionSet(controls.set);
        if (instance) xrDestroyInstance(instance);
    }
};
}

void android_main(android_app* app)
{
    auto activity = app->activity;
    JNIEnv* env = nullptr;
    activity->vm->AttachCurrentThread(&env,nullptr);
    try
    {
        vr::App game(activity,env);
        game.run(app);
    }
    catch (const std::exception& e)
    {
        __android_log_print(ANDROID_LOG_ERROR,"USP-VR","%s",e.what());
    }
    app->onInputEvent = nullptr;
    app->onAppCmd = nullptr;
    activity->vm->DetachCurrentThread();
    if (!app->destroyRequested) ANativeActivity_finish(activity);
    while (!app->destroyRequested)
    {
        android_poll_source* source = nullptr;
        if (ALooper_pollOnce(-1,nullptr,nullptr,reinterpret_cast<void**>(&source)) >= 0 && source)
            source->process(app,source);
    }
}
