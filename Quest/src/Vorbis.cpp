#include <jni.h>
#include <unistd.h>
#include <vorbis/vorbisfile.h>
#include <array>
#include <memory>

// Full-track loads only. Read batches of Vorbis packets locally instead of
// sending each packet through Android's codec service. The Java worker retains
// ownership of its descriptor, mixer, cancellation checks and atomic cache.
extern "C" JNIEXPORT jboolean JNICALL
Java_dev_uscvr_rhythm_SongActivity_decodeVorbis(JNIEnv* env,jclass,jint fd,jobject mixer,jobject cancel)
{
    const int copy=dup(fd);
    if (copy<0) return false;
    FILE* file=fdopen(copy,"rb");
    if (!file) { close(copy); return false; }

    OggVorbis_File stream{};
    if (ov_open(file,&stream,nullptr,0)<0) { fclose(file); return false; }
    std::unique_ptr<OggVorbis_File,decltype(&ov_clear)> guard(&stream,ov_clear);
    const auto* info=ov_info(&stream,0);
    if (!info || ov_streams(&stream)!=1 || info->channels<1 || info->channels>2 ||
        info->rate<8000 || info->rate>192000) return false;

    const auto append=env->GetMethodID(env->GetObjectClass(mixer),"append","(Ljava/nio/ByteBuffer;II)V");
    if (!append) return false;
    const auto cancelled=env->GetMethodID(env->GetObjectClass(cancel),"getAsBoolean","()Z");
    if (!cancelled) return false;
    // Once samples have been emitted, never append fallback audio to a
    // partial decode. Propagate errors so the worker discards its temp file.
    auto fail=[&](const char* reason) {
        env->ThrowNew(env->FindClass("java/io/IOException"),reason);
        return JNI_FALSE;
    };
    std::array<char,32768> pcm;
    bool started=false;
    for (;;)
    {
        const bool stop=env->CallBooleanMethod(cancel,cancelled);
        if (env->ExceptionCheck()) return false;
        if (stop) return fail("Decode cancelled");
        int used=0;
        while (used<int(pcm.size()))
        {
            int section=0;
            const long n=ov_read(&stream,pcm.data()+used,int(pcm.size())-used,0,2,1,&section);
            if (n==0) break;
            if (n<0 || section!=0) return started ? fail("Invalid Vorbis stream") : JNI_FALSE;
            used+=int(n);
        }
        if (!used) return started;
        auto data=env->NewDirectByteBuffer(pcm.data(),used);
        if (!data) return false;
        env->CallVoidMethod(mixer,append,data,jint(info->rate),jint(info->channels));
        env->DeleteLocalRef(data);
        if (env->ExceptionCheck()) return false;
        started=true;
    }
}
