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
        layout(location=3) in uint finish;
        flat out highp uint material;
        out highp vec2 atlas;
        out highp vec2 stage;
        out highp vec3 world;
        uniform vec4 q, fov;
        uniform vec3 offset;
        out vec4 tint;
        void main() {
            vec3 p = position + 2.0*cross(q.xyz, cross(q.xyz,position)+q.w*position) + offset;
            vec2 xy = (2.0*p.xy + p.z*(fov.zw+fov.xy))/(fov.zw-fov.xy);
            // The blackout covers each full eye, independent of pose and panel scale.
            gl_Position = finish == 9u ? vec4(position.xy,0.0,1.0) : vec4(xy,-p.z-0.10,-p.z);
            atlas = uv;
            stage = position.xy;
            world = position;
            material = finish;
            tint = vec4(pow(color.rgb, vec3(2.2)), color.a);
        })");
    GLuint fs = shader(GL_FRAGMENT_SHADER, R"(#version 300 es
        precision mediump float;
        in highp vec2 atlas;
        in highp vec2 stage;
        in highp vec3 world;
        flat in highp uint material;
        uniform highp float shimmer;
        uniform highp vec3 eye;
        uniform sampler2D glyphs;
        uniform sampler2D jackets;
        in vec4 tint;
        out vec4 pixel;
        highp float grain(highp vec2 point) {
            highp vec3 a = fract(point.xyx * vec3(.1031,.1030,.0973));
            a += dot(a,a.yzx+33.33);
            return fract((a.x+a.y)*a.z);
        }
        highp float noise2d(highp vec2 at) {
            highp vec2 u = fract(at), i = floor(at);
            u = u*u*(3.0-2.0*u);
            return mix(mix(grain(i),grain(i+vec2(1,0)),u.x),
                       mix(grain(i+vec2(0,1)),grain(i+1.0),u.x),u.y);
        }

        // Two overhead strips reflected in the deck, dial lids and lenses.
        // The reflection slides across the surface as either eye moves.
        float stripLight(vec2 slope, float spread) {
            float band = abs(abs(slope.x+.29*slope.y)-.32);
            return 1.-smoothstep(.025,.025+spread,band);
        }
        void main() {
            // Local UVs on the plate and world-space highlights shared by both eyes.
            vec2 p = atlas + vec2(2.0, 0.0);
            vec3 rgb = tint.rgb;
            float a = tint.a;
            if (material == 5u) { // Orbital horizon. The four panes share one sky direction.
                highp vec3 d = normalize(world);
                highp float y = d.y + 0.073 + 0.12*d.x*d.x;
                highp vec2 uv = d.xz*vec2(7.0,13.0)/(0.35+abs(y));
                float cloud = noise2d(uv)*0.67+noise2d(uv*3.7)*0.33;
                float edge = exp(-abs(y)*25.0);
                float light = smoothstep(-0.45,0.05,y);
                rgb = y>0.0 ? vec3(.001,.004,.009)+vec3(.012,.043,.073)*exp(-y*6.0)
                            : mix(vec3(.001,.011,.018),vec3(.077,.37,.49),cloud*light*light);
                rgb += vec3(.17,.57,.95)*(edge*0.44+smoothstep(.89,1.0,edge));
            } else if (material == 6u) { // Seamed deck panels and stretched reflections
                highp vec2 st = world.xz;
                vec2 edge = abs(fract(st*vec2(1.22,.78))-.5);
                float seam = smoothstep(.482,.499,max(edge.x,edge.y));
                float polish = noise2d(st*vec2(26.,135.));
                float pool = abs(abs(st.x)-1.57+0.07*polish);
                float beam = exp(-pool*5.0)*(0.25+0.75*polish);
                rgb = (vec3(.008,.017,.024)*(0.62+polish)+
                       beam*vec3(.74,.36,.08)+vec3(.018,.058,.08)*smoothstep(0.,6.,abs(st.y)))*(1.0-.88*seam);
            } else if (material == 7u) { // Banded moon lit from the top left
                highp float z = sqrt(max(0.,1.-dot(p,p)));
                float sun = max(0.,dot(vec3(p,z),vec3(-.79,.54,.25)));
                highp float latitude = dot(p,vec2(-.33,.94))+.11*z;
                float band = noise2d(vec2(p.x*1.6,latitude*24.0));
                rgb = vec3(.009,.018,.028)+vec3(.94,.46,.13)*sun*(.38+.76*band)
                    + vec3(.55,.72,.73)*pow(1.-z,4.)*(.08+sun);
                a *= 1.-smoothstep(.98,1.,dot(p,p));
            } else if (material == 8u) { // Powder-coated aluminium
                highp vec2 st = vec2(world.x+world.z, world.y);
                float grainSize = grain(floor(st*vec2(62.,320.)));
                float rim = 1.0-smoothstep(.0,.17,abs(fract(st.y*1.6)-.04));
                float sky = smoothstep(-.7,.8,world.y);
                rgb = rgb*(.64+.32*grainSize+.34*sky)+vec3(.033,.049,.056)*rim;
            } else if (material == 12u || material == 13u) { // Shallow chip with a bright timing edge
                bool fx=material==13u;
                float side=(1.-abs(p.x))*(fx ? 12. : 6.);
                float face=smoothstep(-.77,-.57,p.y)*(1.-smoothstep(.45,.85,p.y));
                vec3 edge=fx ? vec3(.74,.075,.008) : vec3(.21,.34,.47);
                vec3 body=fx ? vec3(1.,.315,.015) : vec3(.90,.97,1.);
                rgb=mix(edge,body,.32+.68*face);
                rgb=mix(rgb,edge,1.-smoothstep(.10,.24,side));
                rgb=mix(rgb,fx ? vec3(1.,.83,.35) : vec3(1.),1.-smoothstep(-.84,-.72,p.y));
                rgb*=1.-.8*smoothstep(.72,.98,p.y);
                a*=smoothstep(.10,.19,side+1.-abs(p.y));
            } else if (material == 14u) { // Long note with fluted rails
                float x = abs(p.x);
                float ridge = 1.-smoothstep(.02,.105,abs(x-.78));
                float core = 1.-smoothstep(.0,.33,x);
                rgb *= .42+.46*x+.48*core;
                rgb += vec3(.14,.16,.19)*core + vec3(.78)*ridge;
                rgb *= 1.-.78*smoothstep(.90,1.,x);
            } else if (material == 15u) { // Amber falloff on the judgment plane
                float d = abs(p.y);
                float glow = max(0.,1.-d);
                rgb = mix(rgb,vec3(1.,.72,.26),1.-smoothstep(.06,.21,d));
                a *= (.33*glow*glow*glow + .67*(1.-smoothstep(.10,.24,d)))
                    * (1.-smoothstep(.83,1.,abs(p.x)));
            } else if (material == 16u || material == 18u) { // Speaker and dial light guides
                bool speaker = material == 16u;
                vec2 local = speaker ? p*1.48 : vec2(p.x,-p.y);
                float r = length(local);
                float aa = max(.006,.58*fwidth(r));
                float key = dot(local,vec2(-.46,.89));
                float sheen = .5+.5*key/max(.01,r);
                float level = tint.a;
                vec3 light = rgb*level;
                vec3 metal = vec3(.50,.63,.72);
                float edge = speaker ? .765 : .866;
                float d = abs(r-edge);
                float ring = 1.-smoothstep(.024-aa,.024+aa,d);
                float bloom = max(0.,1.-d/.26);
                vec3 housing = metal*(.023+.12*sheen*sheen);
                housing += metal*(.20+.55*sheen)*(1.-smoothstep(.0,.05+aa,abs(r-.945)));
                housing *= .32+.68*smoothstep(.01,.06,abs(r-.89));
                if (speaker) {
                    // Rolled rubber surround, recessed cone and domed dust cap.
                    float dome = 1.-smoothstep(.22-aa,.22+aa,r);
                    vec2 view = normalize(eye-world).xy;
                    float gloss = max(0.,1.-length(local+vec2(.06,-.12)-.075*view)/.21);
                    vec3 cone = metal*(.012+.067*(1.-sheen)*r);
                    cone += (.022+light*.065)*smoothstep(.26,.54,r);
                    cone *= .26+.74*smoothstep(.0,.12,abs(r-.52));
                    cone += metal*.16*sheen*(1.-smoothstep(.0,.07,abs(r-.60)));
                    // Fade the grille to its average before the holes become subpixel.
                    vec2 cell = local*22.;
                    float detail = 1.-smoothstep(.15,.52,aa*44.);
                    cell.x += .5*mod(floor(cell.y),2.);
                    float hole = 1.-smoothstep(.20,.39,length(fract(cell)-.5));
                    cone *= 1.+detail*(.26-.86*hole);
                    cone += light*.16*(1.-smoothstep(.0,.013+aa,abs(r-.555)));
                    cone = mix(cone,metal*(.012+.54*gloss*gloss)+light*.042,dome);
                    cone += metal*(.10+.32*sheen)*(1.-smoothstep(.0,.023+aa,abs(r-.235)));
                    housing = mix(cone,housing,smoothstep(.67-aa,.67+aa,r));
                } else {
                    vec3 view = normalize(eye-world);
                    float reflection = stripLight(view.xz-.46*local,.22);
                    float turned = .5+.5*cos(95.*r);
                    float rings = (turned-.5)*(1.-smoothstep(.012,.046,aa));
                    vec3 lid = metal*(.026+.115*reflection+.026*rings)+light*.030;
                    lid += metal*.13*sheen*(1.-smoothstep(.0,.025+aa,abs(r-.68)));
                    housing = mix(lid,housing,smoothstep(.71-aa,.71+aa,r));
                }
                float core = 1.-smoothstep(.0,.033+aa,d);
                rgb = housing + light*(bloom*bloom*.23+ring);
                rgb += vec3(.14+.47*core+.17*sheen)*ring*level;
                float body = 1.-smoothstep(1.-aa,1.+aa,r);
                float spill = 1.-smoothstep(1.,1.44,r);
                rgb = mix(light,rgb,body);
                a = mix(speaker ? .04*spill*spill*spill : 0.,1.,body);
            } else if (material == 17u) { // Acrylic encoder barrel
                float x = p.x, y = p.y;
                float rim = x*x;
                float shift = normalize(eye-world).x*.55;
                float strip = 1.-smoothstep(.0,.28,abs(x+.43-shift));
                float bounce = 1.-smoothstep(.0,.16,abs(x-.7-shift));
                float base = smoothstep(-.93,-.55,y);
                float edge = 1.-smoothstep(.02,.20,abs(y-.72));
                float flute = .5+.5*cos(x*69.);
                float detail = 1.-smoothstep(.014,.045,fwidth(x));
                rgb *= tint.a*(.31+.52*rim+.32*base+.25*y+edge);
                rgb *= 1.-.31*detail*flute;
                rgb += vec3(.62,.78,.87)*(.72*strip*strip+.43*bounce*bounce+.47*edge);
                rgb *= .09+.91*base;
                rgb += tint.rgb*(.16+.5*tint.a)*(1.-smoothstep(.02,.10,abs(y+.73)));
                a = 1.;
            } else if (material == 19u) { // Satin finish on the cabinet
                float sky = smoothstep(-1.,1.,p.y);
                float edge = max(abs(p.x),abs(p.y));
                float reflection = 1.-smoothstep(.0,.62,abs(p.x+.3*p.y+.58));
                highp vec2 coat = vec2(world.x,world.y-world.z)*340.;
                float fleck = (noise2d(coat)-.5)*(1.-smoothstep(.45,1.45,length(fwidth(coat))));
                rgb *= .62+.32*sky+.13*reflection-.17*smoothstep(.91,1.,edge)+.042*fleck;
            } else if (material == 20u) { // Recessed light pipe
                float d = abs(p.x);
                float ends = 1.-smoothstep(.93,1.,abs(p.y));
                float core = 1.-smoothstep(.10,.21,d);
                float glow = 1.-smoothstep(.0,1.,d);
                rgb += vec3(.54)*core;
                a *= ends*(core+.36*glow*glow);
            } else if (material == 21u) { // Frosted insert beneath a clear moulded lip
                vec2 view = normalize(eye-world).xz;
                // Compensate for the lens aspect ratio on wide FX keys.
                float edge = 1.-min((1.-abs(p.x))/tint.a,1.-abs(p.y));
                a = 1.;
                float bevel = smoothstep(.73,.98,edge);
                float glint = stripLight(view-.12*p,.07);
                float lip = 1.-smoothstep(.015,.079,abs(edge-.86));
                float diffuse = 1.-smoothstep(.08,1.32,length(p));
                rgb *= .72+.34*diffuse+.09*p.y;
                rgb *= 1.-.32*smoothstep(.70,.82,edge);
                rgb += vec3(.68,.85,1.)*(.17*glint+.045*bevel);
                rgb += (.23+.48*lip)*bevel*(rgb+.33);
                rgb += vec3(.38)*lip*(.48+.37*p.y-.15*p.x);
            } else if (material == 25u) { // Hairline brushed anodized control plate
                highp vec2 st = world.xz*vec2(30.,940.);
                float grainFade = 1.-smoothstep(.4,1.35,fwidth(st.y));
                float brush = (noise2d(st)-.5)*grainFade;
                float reflection = stripLight(normalize(eye-world).xz,.23);
                float edge = max(abs(p.x),abs(p.y));
                rgb *= .73+.23*p.y+.24*brush+.28*reflection;
                rgb *= 1.-.43*smoothstep(.93,1.,edge);
                rgb += vec3(.065,.079,.096)*(1.-smoothstep(.0,.011,abs(edge-.968)));
            } else if (material == 26u) { // Light transmitted down the moving key skirt
                float wall = smoothstep(-1.,.92,p.y);
                float rim = smoothstep(.77,.97,abs(p.x));
                float reflection = stripLight(normalize(eye-world).xz-.42*p,.14);
                rgb *= (.07+.34*wall+.26*rim);
                rgb += vec3(.22)*reflection*wall;
                rgb *= .18+.82*smoothstep(-1.,-.25,p.y);
            } else if (material == 22u) { // Perforated grille
                vec2 cell = p*51.;
                vec2 footprint = fwidth(cell);
                float detail = 1.-smoothstep(.28,.65,max(footprint.x,footprint.y));
                cell.x += .5*mod(floor(cell.y),2.);
                float hole = 1.-smoothstep(.26,.41,length(fract(cell)-.5));
                float recess = smoothstep(.12,.68,abs(p.x));
                rgb *= (.65+detail*(.35-.91*hole))*(.54+.24*recess);
                rgb += vec3(.085,.11,.12)*(1.-hole)*detail*(1.-smoothstep(.0,.13,length(fract(cell)-vec2(.5,.83))));
            } else if (material == 23u || material == 24u) {
                float r=length(p);
                float aa=max(.01,.6*fwidth(r));
                float sheen = .45-.34*dot(p,vec2(.62,.78));
                a *= 1.-smoothstep(1.-aa,1.+aa,r);
                if (material == 23u) { // Recessed socket with engraved index marks
                    float index = r<.6 ? .5 : abs(fract(atan(p.y,p.x)*5.093+.5)-.5);
                    float tick = 1.-smoothstep(.04,.12,index);
                    rgb *= .06+sheen*.34+(.52+sheen)*(1.-smoothstep(.0,.043+aa,abs(r-.93)));
                    rgb += vec3(.43)*tick*smoothstep(.75,.83,r)*(1.-smoothstep(.84,.89,r));
                    rgb *= smoothstep(.69,.79,r);
                } else {
                    float drive = 1.-smoothstep(.09,.16,abs(p.y+.32*p.x));
                    rgb *= sheen*(1.-drive*(1.-smoothstep(.5,.74,r)));
                }
            } else if (material == 2u) { // Halo
                float falloff = max(0.0, 1.0 - dot(p,p));
                a *= falloff * falloff * falloff;
            } else if (material == 1u || material == 4u) { // Alloy and enamel
                // The same overhead strips as the cabinet. Keep text and icons matte.
                float top = smoothstep(.81,1.,p.y);
                float bottom = smoothstep(.70,1.,-p.y);
                float light = stripLight(normalize(eye-world).xy-.06*p,.26);
                if (material == 1u) {
                    highp vec2 grainUV = stage*vec2(29.,340.);
                    float fade = 1.-smoothstep(.5,1.5,length(fwidth(grainUV)));
                    float brush = (noise2d(grainUV)-.5)*fade;
                    rgb *= .96+.10*p.y+.19*brush;
                    rgb += vec3(.65,.84,1.)*(.024*light+.035*top);
                } else {
                    rgb *= .97+.046*p.y-.13*bottom;
                    rgb += vec3(.78,.91,1.)*(.035*light+.084*top);
                }
            } else {
                if (material == 27u) rgb=texture(jackets,atlas).rgb;
                else if (atlas.x >= 0.0) a *= texture(glyphs,atlas).r;
                if (material == 11u) {
                    // Use the glyph's own height in its 96px cell. The
                    // spectrum stays registered in both eyes and on the monitor.
                    float y = fract(atlas.y*float(textureSize(glyphs,0).y)/96.0);
                    vec3 hue = 0.5 + 0.5*cos(6.283185*(y*1.64 + vec3(-0.32,0.35,0.01)));
                    rgb = 0.10 + 0.89*hue + 0.46*(1.0-smoothstep(0.0,0.064,abs(y-0.47)));
                }
                if (material == 3u) { // Foil on the face of a glyph or a facet
                    float stripe = abs(fract(stage.x*0.52 - stage.y*0.31 - shimmer) - 0.5);
                    float glint = 1.0 - smoothstep(0.0,0.10,stripe);
                    float edge = fract(stage.y*7.0 - stage.x*0.32);
                    rgb *= 0.52 + 0.46*smoothstep(0.42,0.46,edge) + 0.28*edge;
                    rgb += vec3(1.0,0.94,0.79)*(0.42*glint + 0.30*(1.0-smoothstep(0.0,0.07,abs(edge-0.46))));
                }
            }
            pixel = vec4(rgb,a);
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
    shimmer = glGetUniformLocation(program,"shimmer");
    eyePosition = glGetUniformLocation(program,"eye");
    glGenFramebuffers(1,&fbo);
    glGenVertexArrays(1,&vao);
    glBindVertexArray(vao);
    glGenBuffers(1,&buffer);
    glBindBuffer(GL_ARRAY_BUFFER,buffer);
    glEnableVertexAttribArray(0);
    glEnableVertexAttribArray(1);
    glEnableVertexAttribArray(2);
    glEnableVertexAttribArray(3);
    glVertexAttribIPointer(3,1,GL_UNSIGNED_INT,sizeof(Vertex),(void*)offsetof(Vertex,finish));
    glVertexAttribPointer(2,2,GL_FLOAT,GL_FALSE,sizeof(Vertex),(void*)offsetof(Vertex,u));
    AAsset* font = AAssetManager_open(assets,"type.bin",AASSET_MODE_BUFFER);
    if (!font || AAsset_getLength(font) != Scene::FontHeader + Scene::AtlasSize*Scene::AtlasSize) throw std::runtime_error("Missing font atlas");
    auto bytes = static_cast<const uint8_t*>(AAsset_getBuffer(font));
    if (!bytes) throw std::runtime_error("Unreadable font atlas");
    scene.loadFont(bytes);
    glUniform1i(glGetUniformLocation(program,"glyphs"),0);
    glActiveTexture(GL_TEXTURE0);
    glGenTextures(1,&texture);
    glBindTexture(GL_TEXTURE_2D,texture);
    glTexImage2D(GL_TEXTURE_2D,0,GL_R8,Scene::AtlasSize,Scene::AtlasSize,0,GL_RED,GL_UNSIGNED_BYTE,bytes+Scene::FontHeader);
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    AAsset_close(font);
    glUniform1i(glGetUniformLocation(program,"jackets"),1);
    glGenTextures(1,&jacketTexture);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D,jacketTexture);
    constexpr int size=Scene::Columns*Scene::Tile;
    glTexStorage2D(GL_TEXTURE_2D,1,GL_SRGB8_ALPHA8,size,size);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glActiveTexture(GL_TEXTURE0);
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
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D,jacketTexture);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D,texture);
        glEnable(GL_BLEND);
        glBlendFuncSeparate(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA,GL_ONE,GL_ONE_MINUS_SRC_ALPHA);
        glBindFramebuffer(GL_FRAMEBUFFER,fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,eye.images[index].image,0);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
            throw std::runtime_error("Invalid eye framebuffer");
        glViewport(0,0,eye.width,eye.height);
        glClearColor(0.003f,0.004f,0.005f,1);
        glClear(GL_COLOR_BUFFER_BIT);
        const auto& view = views[i];
        auto inv = inverse(rotation(view.pose.orientation));
        auto q = inv * rotation(origin.orientation);
        auto delta = rotate(inv, relative(origin.position,view.pose.position));
        const auto camera = rotate(local,relative(view.pose.position,origin.position));
        glUniform3f(eyePosition,camera.x,camera.y,camera.z);
        glUniform1f(shimmer,std::fmod(game.menuTime*0.16f,1.f));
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

void Renderer::putJacket(const std::string& id,const std::string& rgba)
{
    constexpr int side=Scene::Tile;
    const int slot=int(nextSlot++%slots.size());
    scene.jackets.erase(slots[slot]);
    slots[slot]=id;
    const bool valid=rgba.size()==side*side*4;
    scene.jackets[id]=valid ? slot : -1;
    if (!valid) return;
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D,jacketTexture);
    glTexSubImage2D(GL_TEXTURE_2D,0,slot%Scene::Columns*side,slot/Scene::Columns*side,
                    side,side,GL_RGBA,GL_UNSIGNED_BYTE,rgba.data());
    glActiveTexture(GL_TEXTURE0);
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
