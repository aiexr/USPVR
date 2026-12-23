#pragma once
#include "Scene.hpp"

#define XR_USE_PLATFORM_ANDROID
#define XR_USE_GRAPHICS_API_OPENGL_ES
#include <jni.h>
#include <android/asset_manager.h>
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>

namespace vr
{
void check(XrResult result, const char* operation);
#define XR(call) check((call), #call)
constexpr auto Stereo = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
constexpr XrPosef Identity = {{0,0,0,1},{0,0,0}};
inline Rotation rotation(XrQuaternionf q) { return {q.x,q.y,q.z,q.w}; }
inline Point relative(XrVector3f a, XrVector3f b) { return {a.x-b.x,a.y-b.y,a.z-b.z}; }

class Renderer
{
public:
    XrGraphicsBindingOpenGLESAndroidKHR binding{XR_TYPE_GRAPHICS_BINDING_OPENGL_ES_ANDROID_KHR};
    void init(XrInstance instance, XrSystemId system, AAssetManager* assets);
    void createEyes(XrInstance instance, XrSystemId system, XrSession session);
    void render(const Game& game, const XrPosef& origin, const XrView* views,
                XrCompositionLayerProjectionView* layers);
    bool knownJacket(const std::string& id) const { return scene.jackets.count(id); }
    void putJacket(const std::string& id,const std::string& rgba);
    void clearJackets() { scene.jackets.clear(); }
    ~Renderer();

private:
    struct Eye
    {
        XrSwapchain chain{};
        int width = 0, height = 0;
        std::vector<XrSwapchainImageOpenGLESKHR> images;
    };
    Eye eyes[2];
    Scene scene;
    GLuint jacketTexture=0;
    std::array<std::string,Scene::Columns*Scene::Columns> slots;
    size_t nextSlot=0;
    EGLSurface surface = EGL_NO_SURFACE;
    GLuint program = 0, buffer = 0, fbo = 0, texture = 0, vao = 0;
    GLint orientation, translation, tangents, shimmer, eyePosition;
};
}
