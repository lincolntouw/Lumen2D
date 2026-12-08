#pragma once
// LogBus: one global place where every log line goes (script print/warn/errors,
// build output, engine messages). UI widgets such as OutputView listen to it.

#include <QObject>
#include <QString>

namespace lumen {

enum class LogLevel { Info, Warning, Error, System };

class LogBus : public QObject
{
    Q_OBJECT
public:
    static LogBus& instance();

    void info(const QString& text)    { emit message(LogLevel::Info, text); }
    void warning(const QString& text) { emit message(LogLevel::Warning, text); }
    void error(const QString& text)   { emit message(LogLevel::Error, text); }
    void system(const QString& text)  { emit message(LogLevel::System, text); }

signals:
    void message(lumen::LogLevel level, const QString& text);

private:
    LogBus() = default;
};

// Shorthand: lumen::log().info("hello");
inline LogBus& log() { return LogBus::instance(); }

} // namespace lumen
