#include "stdafx.h"
#ifdef __ANDROID__
#include <android/log.h>
#endif

Logger::Logger() : m_impl(nullptr) {}
Logger::~Logger() = default;
Logger& Logger::Get()
{
    static Logger logger;
    return logger;
}

void Logger::Log(const String& message, Severity severity)
{
    if (severity < Severity::Warning) return;
#ifdef __ANDROID__
    __android_log_write(ANDROID_LOG_WARN, "USC", message.c_str());
#else
    std::fprintf(stderr, "USC: %s\n", message.c_str());
#endif
}

void Log(const String& message, Logger::Severity severity)
{
    Logger::Get().Log(message, severity);
}
