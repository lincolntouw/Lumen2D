#pragma once
// EditorDocument: base class for anything that opens in a center tab and can
// be saved - scripts (ScriptDocument) and scenes (SceneDocument). CenterTabs
// handles saving, closing and renaming through this interface, so a new file
// type only needs a subclass plus a line in CenterTabs::openFile().

#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QWidget>

namespace lumen {

class EditorDocument : public QWidget
{
    Q_OBJECT
public:
    using QWidget::QWidget;

    virtual QString filePath() const = 0;
    virtual void setFilePath(const QString& path) = 0;   // e.g. after a rename in the Explorer
    virtual bool isModified() const = 0;
    virtual bool load(QString* error = nullptr) = 0;
    virtual bool save(QString* error = nullptr) = 0;
    virtual bool saveAs(const QString& newPath, QString* error = nullptr) = 0;
    virtual QString saveFilter() const { return "All files (*)"; }   // for the Save As dialog

    // "main.luau*" when modified
    QString displayName() const { return QFileInfo(filePath()).fileName() + (isModified() ? "*" : ""); }

    // What the file on disk looked like when this document last loaded or
    // saved it. CenterTabs compares against it to notice changes made outside
    // Studio (another editor, a script, a tool) and ignore its own saves.
    // Subclasses call rememberDisk() at the end of load() and save().
    void rememberDisk() { m_diskHash = hashOfFile(filePath()); }
    bool diskDiffers() const { return hashOfFile(filePath()) != m_diskHash; }

signals:
    void titleChanged();

private:
    static QByteArray hashOfFile(const QString& path)
    {
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly))
            return {};
        return QCryptographicHash::hash(f.readAll(), QCryptographicHash::Sha1);
    }

    QByteArray m_diskHash;
};

} // namespace lumen