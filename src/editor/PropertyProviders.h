#pragma once
// PropertyProviders: decides WHAT the Properties panel shows for a file or
// folder, and how editable rows write their new value back.
//
// Every file gets the generic "File"/"Folder" group. Extra groups come from
// providers registered per file extension in PropertyProviders.cpp - that's
// where to add richer (and editable) properties for your own file types later
// (e.g. ".scene", ".anim").

#include <QList>
#include <QString>
#include <QStringList>
#include <functional>

namespace lumen {

struct Project;

// Filled in by a setter to tell the panel what happened.
struct PropertyEditResult
{
    QString error;                // shown to the user if the setter returns false
    QString newPath;              // set if the file/folder was renamed
    bool projectChanged = false;  // set if project.lumen was rewritten
};

using PropertySetter = std::function<bool(const QString& value, PropertyEditResult& result)>;

struct PropertyRow
{
    // Number = decimal. Path = a file in the project (relative path): typed,
    // picked by clicking a file in the Explorer, or dropped from the Explorer.
    // Choice = a drop-down of `choices` (typing anything else too if `freeText`).
    enum Kind { ReadOnly, Text, Integer, Number, Color, Bool, Path, Choice };

    QString name;
    QString value;           // Bool rows use "true" / "false"
    Kind kind = ReadOnly;
    PropertySetter set;      // required for every kind except ReadOnly
    int min = 0, max = 100000;   // Integer range (Number rows allow any value)
    QStringList extensions;      // Path rows: allowed file extensions ("luau"); empty = any file
    QStringList choices;         // Choice rows
    bool freeText = false;       // Choice rows: other values can be typed
};

struct PropertyGroup
{
    QString title;
    QList<PropertyRow> rows;

    void add(const QString& name, const QString& value)
    {
        rows.append({name, value, PropertyRow::ReadOnly, {}});
    }
    PropertyRow& addEditable(const QString& name, const QString& value, PropertyRow::Kind kind,
                             PropertySetter setter)
    {
        rows.append({name, value, kind, std::move(setter)});
        return rows.last();
    }
    // A project file, e.g. addPath("Image", e.image, {"png", "jpg"}, setter).
    PropertyRow& addPath(const QString& name, const QString& value, const QStringList& extensions,
                         PropertySetter setter)
    {
        PropertyRow& row = addEditable(name, value, PropertyRow::Path, std::move(setter));
        row.extensions = extensions;
        return row;
    }
    // A drop-down, e.g. addChoice("Align", "left", {"left", "center", "right"}, setter).
    PropertyRow& addChoice(const QString& name, const QString& value, const QStringList& choices,
                           PropertySetter setter, bool freeText = false)
    {
        PropertyRow& row = addEditable(name, value, PropertyRow::Choice, std::move(setter));
        row.choices = choices;
        row.freeText = freeText;
        return row;
    }
};

// `project` may be null (no project open).
QList<PropertyGroup> propertiesFor(const QString& path, const Project* project);

} // namespace lumen
