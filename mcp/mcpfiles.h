#ifndef MCPFILES_H
#define MCPFILES_H

#include <QString>

/*
 * The one folder agents may load files from and save files to (Preferences > AI Agent Access).
 * Paths are taken relative to it; absolute paths, "..", and links that lead outside it are refused.
 * QtCore only, so it can be unit tested.
 */
class McpFileSandbox
{
public:
    void setRoot(const QString &folder) { mRoot = folder; }
    QString root() const { return mRoot; }

    //The default folder: SavvyCAN in the user's documents.
    static QString defaultRoot();

    enum Mode { ExistingFile, NewFile, ExistingFolder };

    //Turns what an agent passed into an absolute path inside the folder. For NewFile the file may
    //exist (overwriting is the tool's decision) but its folder must. Returns false with *error set
    //if the path is outside the folder or missing.
    bool resolve(const QString &path, Mode mode, QString *absolute, QString *error) const;

    //A path as agents see it: relative to the folder, with forward slashes.
    QString display(const QString &absolute) const;

private:
    QString canonicalRoot(QString *error) const;
    static bool isInside(const QString &canonicalPath, const QString &canonicalRoot);

    QString mRoot;
};

#endif // MCPFILES_H
