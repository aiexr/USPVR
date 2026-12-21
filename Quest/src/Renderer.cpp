#include "Renderer.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace vr
{
static GLuint shader(GLenum type, const char* text)
{
    GLuint id = glCreateShader(type);
    glShaderSource(id, 1, &text, nullptr);
    glCompileShader(id);
    GLint success = 0;
    glGetShaderiv(id, GL_COMPILE_STATUS, &success);
    if (!success)
    {
        char message[1024]{};
        glGetShaderInfoLog(id, sizeof(message), nullptr, message);
        throw std::runtime_error(message);
    }
    return id;
}

void Renderer::init(XrInstance instance, XrSystemId system, AAssetManager* assets)
{
    PFN_xrGetOpenGLESGraphicsRequirementsKHR requirements = nullptr;
    XR(xrGetInstanceProcAddr(instance, "xrGetOpenGLESGraphicsRequirementsKHR",
                             reinterpret_cast<PFN_xrVoidFunction*>(&requirements)));
    XrGraphicsRequirementsOpenGLESKHR supported{XR_TYPE_GRAPHICS_REQUIREMENTS_OPENGL_ES_KHR};
    XR(requirements(instance, system, &supported));

    auto display = binding.display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    EGLint config[] = {EGL_SURFACE_TYPE,EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE,EGL_OPENGL_ES3_BIT,
                       EGL_RED_SIZE,8, EGL_GREEN_SIZE,8, EGL_BLUE_SIZE,8, EGL_ALPHA_SIZE,8, EGL_NONE};
    EGLint count = 0;
    if (!eglInitialize(display, nullptr, nullptr) ||
        !eglChooseConfig(display, config, &binding.config, 1, &count) || !count)
        throw std::runtime_error("EGL config");
    EGLint context[] = {EGL_CONTEXT_CLIENT_VERSION,3,EGL_NONE};
    EGLint pbuffer[] = {EGL_WIDTH,16,EGL_HEIGHT,16,EGL_NONE};
    binding.context = eglCreateContext(display, binding.config, EGL_NO_CONTEXT, context);
    surface = eglCreatePbufferSurface(display, binding.config, pbuffer);
    if (!eglMakeCurrent(display, surface, surface, binding.context)) throw std::runtime_error("EGL context");

    program = glCreateProgram();
    GLuint vs = shader(GL_VERTEX_SHADER, R"(#version 300 es
        layout(location=0) in vec3 position;
        layout(location=1) in vec4 color;
        layout(location=2) in vec2 uv;
        out vec2 atlas;
        uniform vec4 q, fov;
        uniform vec3 offset;
        out vec4 tint;
        void main() {
            vec3 p = position + 2.0*cross(q.xyz, cross(q.xyz,position)+q.w*position) + offset;
            vec2 xy = (2.0*p.xy + p.z*(fov.zw+fov.xy))/(fov.zw-fov.xy);
            gl_Position = vec4(xy, -p.z-0.10, -p.z);
            atlas = uv;
            tint = vec4(pow(color.rgb, vec3(2.2)), color.a);
        })");
    GLuint fs = shader(GL_FRAGMENT_SHADER, R"(#version 300 es
        precision mediump float;
        in highp vec2 atlas;
        uniform sampler2D glyphs;
        in vec4 tint;
        out vec4 pixel;
        void main() {
            float coverage = atlas.x < 0.0 ? 1.0 : texture(glyphs, atlas).r;
            pixel = vec4(tint.rgb, tint.a * coverage);
        })");
    glAttachShader(program, vs);
    glAttachShader(program, fs);
    glLinkProgram(program);
    glDeleteShader(vs);
    glDeleteShader(fs);
    GLint linked;
    glGetProgramiv(program, GL_LINK_STATUS, &linked);
    if (!linked) throw std::runtime_error("GLES program link");
    glUseProgram(program);
    orientation = glGetUniformLocation(program,"q");
    translation = glGetUniformLocation(program,"offset");
    tangents = glGetUniformLocation(program,"fov");
    glGenFramebuffers(1,&fbo);
    glGenVertexArrays(1,&vao);
    glBindVertexArray(vao);
    glGenBuffers(1,&buffer);
    glBindBuffer(GL_ARRAY_BUFFER,buffer);
    glEnableVertexAttribArray(0);
    glEnableVertexAttribArray(1);
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2,2,GL_FLOAT,GL_FALSE,sizeof(Vertex),(void*)offsetof(Vertex,u));
    AAsset* font = AAssetManager_open(assets,"type.bin",AASSET_MODE_BUFFER);
    if (!font || AAsset_getLength(font) != 192 + 1536*1152) throw std::runtime_error("Missing font atlas");
    auto bytes = static_cast<const uint8_t*>(AAsset_getBuffer(font));
    std::copy_n(bytes,192,scene.advance.begin());
    glUniform1i(glGetUniformLocation(program,"glyphs"),0);
    glActiveTexture(GL_TEXTURE0);
    glGenTextures(1,&texture);
    glBindTexture(GL_TEXTURE_2D,texture);
    glTexImage2D(GL_TEXTURE_2D,0,GL_R8,1536,1152,0,GL_RED,GL_UNSIGNED_BYTE,bytes+192);
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    AAsset_close(font);
    if (glGetError() != GL_NO_ERROR) throw std::runtime_error("Font texture upload");
    glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,sizeof(Vertex),nullptr);
    glVertexAttribPointer(1,4,GL_UNSIGNED_BYTE,GL_TRUE,sizeof(Vertex),(void*)offsetof(Vertex,r));
}

void Renderer::createEyes(XrInstance instance, XrSystemId system, XrSession session)
{
    uint32_t count;
    XR(xrEnumerateSwapchainFormats(session,0,&count,nullptr));
    std::vector<int64_t> formats(count);
    XR(xrEnumerateSwapchainFormats(session,count,&count,formats.data()));
    if (std::find(formats.begin(),formats.end(),GL_SRGB8_ALPHA8) == formats.end())
        throw std::runtime_error("Missing sRGB swapchain");
    XrViewConfigurationView sizes[2] = {{XR_TYPE_VIEW_CONFIGURATION_VIEW},{XR_TYPE_VIEW_CONFIGURATION_VIEW}};
    XR(xrEnumerateViewConfigurationViews(instance,system,Stereo,2,&count,sizes));
    if (count != 2) throw std::runtime_error("Expected stereo views");
    for (int i = 0; i < 2; ++i)
    {
        Eye& eye = eyes[i];
        XrSwapchainCreateInfo info{XR_TYPE_SWAPCHAIN_CREATE_INFO};
        info.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_SAMPLED_BIT;
        info.format = GL_SRGB8_ALPHA8;
        info.sampleCount = info.faceCount = info.arraySize = info.mipCount = 1;
        info.width = eye.width = sizes[i].recommendedImageRectWidth;
        info.height = eye.height = sizes[i].recommendedImageRectHeight;
        XR(xrCreateSwapchain(session,&info,&eye.chain));
        XR(xrEnumerateSwapchainImages(eye.chain,0,&count,nullptr));
        eye.images.resize(count,{XR_TYPE_SWAPCHAIN_IMAGE_OPENGL_ES_KHR});
        XR(xrEnumerateSwapchainImages(eye.chain,count,&count,
                                      reinterpret_cast<XrSwapchainImageBaseHeader*>(eye.images.data())));
    }
}

void Renderer::render(const Game& game, const XrPosef& origin, const XrView* views,
                      XrCompositionLayerProjectionView* layers)
{
    const auto a = views[0].pose.position, b = views[1].pose.position;
    const XrVector3f head{(a.x+b.x)/2,(a.y+b.y)/2,(a.z+b.z)/2};
    auto local = inverse(rotation(origin.orientation));
    scene.draw(game,rotate(local,relative(head,origin.position)),local*rotation(views[0].pose.orientation));
    glBindBuffer(GL_ARRAY_BUFFER,buffer);
    glBufferData(GL_ARRAY_BUFFER,scene.vertices.size()*sizeof(Vertex),scene.vertices.data(),GL_STREAM_DRAW);
    for (int i = 0; i < 2; ++i)
    {
        auto& eye = eyes[i];
        uint32_t index;
        XrSwapchainImageWaitInfo wait{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
        wait.timeout = XR_INFINITE_DURATION;
        XR(xrAcquireSwapchainImage(eye.chain,nullptr,&index));
        XR(xrWaitSwapchainImage(eye.chain,&wait));
        // Rebind our draw state after the runtime acquires each eye image.
        glUseProgram(program);
        glBindVertexArray(vao);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D,texture);
        glEnable(GL_BLEND);
        glBlendFuncSeparate(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA,GL_ONE,GL_ONE_MINUS_SRC_ALPHA);
        glBindFramebuffer(GL_FRAMEBUFFER,fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,eye.images[index].image,0);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
            throw std::runtime_error("Invalid eye framebuffer");
        glViewport(0,0,eye.width,eye.height);
        glClearColor(0.002f,0.003f,0.012f,1);
        glClear(GL_COLOR_BUFFER_BIT);
        const auto& view = views[i];
        auto inv = inverse(rotation(view.pose.orientation));
        auto q = inv * rotation(origin.orientation);
        auto delta = rotate(inv, relative(origin.position,view.pose.position));
        glUniform4f(orientation,q.x,q.y,q.z,q.w);
        glUniform3f(translation,delta.x,delta.y,delta.z);
        glUniform4f(tangents,std::tan(view.fov.angleLeft),std::tan(view.fov.angleDown),
                    std::tan(view.fov.angleRight),std::tan(view.fov.angleUp));
        glDrawArrays(GL_TRIANGLES,0,scene.vertices.size());
        glFlush();
        XR(xrReleaseSwapchainImage(eye.chain,nullptr));
        layers[i] = {XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW};
        layers[i].pose = view.pose;
        layers[i].fov = view.fov;
        layers[i].subImage = {eye.chain,{{0,0},{eye.width,eye.height}},0};
    }
}

Renderer::~Renderer()
{
    for (auto& eye : eyes) if (eye.chain) xrDestroySwapchain(eye.chain);
    if (binding.context)
    {
        eglMakeCurrent(binding.display,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT);
        eglDestroyContext(binding.display,binding.context);
    }
    if (surface) eglDestroySurface(binding.display,surface);
    if (binding.display) eglTerminate(binding.display);
}
}
