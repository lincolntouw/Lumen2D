#pragma once
// ImageDocument: the tab an image opens in. View it (zoom, pan, fit, 100%,
// a checkerboard behind transparent pixels) and make simple edits: rotate 90°
// either way and flip, with undo/redo, then save over the file (Ctrl+S).
//
//   wheel / Ctrl+wheel   zoom around the mouse      drag   pan
//   Ctrl+0 fit   Ctrl+1 100%   Ctrl+= / Ctrl+- zoom (View menu)   double-click: fit / 100%
//   Ctrl+R / Ctrl+Shift+R rotate   H / V flip   Ctrl+Z / Ctrl+Y undo / redo
//
// Pixel art stays crisp: zoomed in, pixels are drawn as blocks.
// SVG and GIF files open view-only (editing would flatten them).

#include "EditorDocument.h"

#include <QImage>
#include <vector>

class QLabel;
class QAction;

namespace lumen {

class ImageCanvas;

class ImageDocument : public EditorDocument
{
    Q_OBJECT
public:
    explicit ImageDocument(const QString& path, QWidget* parent = nullptr);

    QString filePath() const override { return m_path; }
    void setFilePath(const QString& path) override;
    bool isModified() const override { return m_index != m_savedIndex; }
    bool load(QString* error = nullptr) override;
    bool save(QString* error = nullptr) override;
    bool saveAs(const QString& newPath, QString* error = nullptr) override;
    QString saveFilter() const override;

    bool canEdit() const { return m_editable; }
    void undo();
    void redo();
    void rotate(int degrees);        // 90 or -90
    void flip(bool horizontal);
    void zoomStep(int direction);

private:
    void push(const QImage& image);   // a new edit (drops anything that was undone)
    void showCurrent();
    void updateInfo();

    QString m_path;
    bool m_editable = true;
    std::vector<QImage> m_history;    // every state; m_index is the one shown
    int m_index = 0;
    int m_savedIndex = 0;             // the state that matches the file
    ImageCanvas* m_canvas;
    QLabel* m_info;
    QList<QAction*> m_editActions;
};

} // namespace lumen
